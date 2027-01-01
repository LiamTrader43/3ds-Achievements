#include "update.h"

#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include <curl/curl.h>
#include <mbedtls/ssl.h>

#include "achievements.h"     // ACHIEVEMENTS_GAMES
#include "hero.h"
#include "update_release.h"
#include "update_tree.h"
#include "update_zip.h"

#ifndef APP_VERSION
#error "APP_VERSION comes from the Makefile's VERSION"
#endif

#define OWNER_REPO     "LiamTrader43/3ds-Achievements"
#define BRANCH          "main"
#define TREE_URL        "https://api.github.com/repos/" OWNER_REPO "/git/trees/" BRANCH "?recursive=1"
#define RAW_URL         "https://raw.githubusercontent.com/" OWNER_REPO "/" BRANCH "/achievements"
#define RELEASE_URL     "https://api.github.com/repos/" OWNER_REPO "/releases/latest"
#define DOWNLOAD_PREFIX "https://github.com/" OWNER_REPO "/releases/download/"     // the only place the zip may come from
#define DIRECTORY       "/achievements"
#define VERSIONS_PATH   DIRECTORY "/versions.txt"       // the GitHub ID of each file on the card
#define LOG_PATH        DIRECTORY "/update.log"         // what the last check found
#define BUFFER_SIZE     (320 * 1024)
_Static_assert(HERO_BYTES < BUFFER_SIZE, "a background must fit in the download buffer");
_Static_assert(UPDATE_STORE_MOST < BUFFER_SIZE, "so must a store file");
#define STACK_SIZE      0x20000     // the TLS handshake needs a lot of stack
#define SOC_BUFFER_SIZE 0x100000
#define CONNECT_SECONDS 15L
#define TRANSFER_SECONDS 120L
#define STOP_WAIT_NS    3000000000LL
#define RECEIVE_BUFFER  (64 * 1024L)    // curl's receive buffer
#define IDLE_NS         16666667LL      // a progress loop with nothing new to show waits a frame
#define PROGRESS_MS     100             // and shows the app update's KB at most this often
#define VERSIONS_MOST   (64 * 1024)     // versions.txt, kept in memory
#define VERSIONS_SAVE_MS 30000          // written at most this often while files download, and at the end (each
                                        // save can cost the SD card a second: a download cut off refetches a few)
#define SAVER_STACK     0x8000          // the thread that saves files while the next ones download
#define QUEUE_MOST      16              // files downloaded and waiting to be saved, at most
#define QUEUE_BYTES     (4 * 1024 * 1024)   // and their bytes (one bigger file still goes alone)

// The app's own update: the release zip and what's taken from it (the paths Universal-Updater
// uses too). The tracker and the app are only replaced once the new copies are complete and
// checked, and the zip is deleted afterwards.
#define APP_ZIP_PATH    DIRECTORY "/app-update.zip"
#define ZIP_SECONDS     900L        // a whole release on slow Wi-Fi
#define STALL_SECONDS   30L         // but not one that has stopped coming
#define TRIES           4           // a request the network drops is tried up to this many times,
#define RETRY_WAIT_MS   1000        // waiting 1 s before the second try, then 2, then 4
#define GIVE_UP_AFTER   3           // a download stops once this many files in a row couldn't be had
#define RETRY_LOG_MOST  40          // retries noted in update.log for each check or download
#define FILE_BUFFER     (64 * 1024)
#define PATH_CAPACITY   256
#define TRACKER_ENTRY   "luma/sysmodules/0004013000AC4102.cxi"
#define TRACKER_PATH    "sdmc:/" TRACKER_ENTRY
#define APP_3DSX_ENTRY  "3ds/achievements-viewer.3dsx"
#define APP_3DSX_PATH   "sdmc:/" APP_3DSX_ENTRY             // if the Homebrew Launcher didn't say
#define APP_CIA_ENTRY   "cias/achievements.cia"
#define APP_CIA_PATH    "sdmc:" DIRECTORY "/app-update.cia"   // the CIA taken out of the zip (+ ".tmp" while used)
#define CIA_BLOCK       0x20000                               // handed to the system 128 KB at a time
#define STORE_PREFIX    "achievements/store/"                // the store's files (store.h), in the zip
#define STORE_DIR       "sdmc:/achievements/store"           // and on the SD card
#define STORE_MOST      32

#define ERROR_BAD_STATUS    ((Result)0xE0000001)
#define ERROR_TOO_BIG       ((Result)0xE0000002)
#define ERROR_MISMATCH      ((Result)0xE0000003)        // GitHub's copies are still catching up
#define ERROR_WRITE         ((Result)0xE0000004)
#define ERROR_THREAD        ((Result)0xE0000005)
#define ERROR_NO_CURL       ((Result)0xE0000006)
#define ERROR_NO_ENTRY      ((Result)0xE0000007)        // the release zip lacks a file the update needs
#define ERROR_APP_PATH      ((Result)0xE0000008)        // where the running .3dsx is isn't known
#define ERROR_NO_RELEASE    ((Result)0xE0000009)        // no newer release was found
#define ERROR_NO_MEMORY     ((Result)0xE000000A)
#define ERROR_CURL(code)    ((Result)(0xE1000000u | (u32)(code)))
#define ERROR_ZIP(code)     ((Result)(0xE2000000u | (u32)(code)))

typedef enum { STATE_IDLE, STATE_CHECKING, STATE_CHECKED, STATE_REPORTED } State;

static u8               s_buffer[BUFFER_SIZE];
static UpdateFile       s_files[UPDATE_MAX_FILES];
static int              s_fileCount;
static Thread           s_thread;
static u32             *s_socBuffer;
static bool             s_socReady, s_sslReady, s_curlReady;
static volatile bool    s_abort;
static volatile bool    s_downloadFinished;
static volatile int     s_downloadDone;
static volatile Result  s_downloadResult;
static char             s_error[CURL_ERROR_SIZE];
static volatile State   s_state;
static Result           s_checkResult;
static u32              s_checkStatus, s_checkSize;
static int              s_checkParsed;

// The latest release, and the app's own update.
static UpdateRelease    s_release;
static bool             s_releaseParsed, s_appNewer;
static Result           s_releaseResult;
static u32              s_releaseStatus;
static char             s_releaseError[CURL_ERROR_SIZE];
static char             s_appPath[PATH_CAPACITY];       // the running .3dsx, or "" if not known
static volatile u32     s_zipBytes;                     // downloaded so far
static volatile bool    s_installing;                   // the download is done, the files are being replaced

// Every request goes through one curl handle (the update threads run one at a time), so a
// connection it opened stays open for the next request to the same host, with its name lookup
// and TLS session: each new connection to GitHub costs an Old 3DS seconds of TLS handshake,
// which once came to most of a download's time.
static CURL            *s_curl;

// What the requests since the last NetReset took, added up, for update.log.
typedef struct
{
    u32 requests, connections, retries;
    u64 bytes;
    u64 lookupUs, connectUs, tlsUs, waitUs, receiveUs;  // curl's times
    u64 saveMs;                                         // saving files on the SD card (alongside the downloads)
    u64 sdWaitMs;                                       // the downloads waiting for the saving to catch up
    u64 startMs;
} NetStats;
static NetStats         s_net;
static char             s_cipher[64];                   // the TLS cipher of the first request since NetReset

// What the app offers GitHub in a TLS handshake. ECDHE with an RSA certificate: checking the
// signature of GitHub's ECDSA certificate costs the 3DS several times more (in Azahar 1.5 s a
// handshake against 0.3 s), and every GitHub host has an RSA one too. ChaCha20 first (the 3DS's
// CPU has no AES instructions); the small curves first. If a handshake fails with these, every
// cipher mbedTLS has is offered from then on.
static const int CIPHERS[] = {
    MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
    0
};
static const mbedtls_ecp_group_id CURVES[] = { MBEDTLS_ECP_DP_CURVE25519, MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_SECP384R1,
                                               MBEDTLS_ECP_DP_NONE };
static bool             s_anyCipher;

static bool             s_wifiHeld;                     // WifiBusy

// versions.txt, read once and changed here; SaveVersions writes it.
static char             s_versions[VERSIONS_MOST];
static size_t           s_versionsUsed;
static bool             s_versionsRead, s_versionsChanged;
static volatile Result  s_appResult;
static bool             s_trackerChanged, s_changed;

typedef struct
{
    u32             used;
    u32             limit;      // the most bytes taken
    bool            overflow;
    FILE           *file;       // where the body goes; NULL = s_buffer
    UpdateSha256   *sha;        // and its hash, for a file
    bool            failed;     // writing the file failed
    u8             *memory;     // where it goes when it isn't a file; NULL = s_buffer
    u32             resumeFrom; // a file: the bytes it had when this try started (asked for the rest)
    bool            started;    // a file: this try's first bytes came
    bool            refused;    // a file: this try's answer wasn't the file's bytes (its status says why)
} Sink;

// The TLS cipher of the connection a transfer uses (curl only gives it during the transfer).
static void NoteCipher(void)
{
    struct curl_tlssessioninfo *info = NULL;
    if (s_cipher[0] == '\0' && s_curl != NULL && curl_easy_getinfo(s_curl, CURLINFO_TLS_SSL_PTR, &info) == CURLE_OK &&
        info != NULL && info->backend == CURLSSLBACKEND_MBEDTLS && info->internals != NULL)
        snprintf(s_cipher, sizeof(s_cipher), "%s", mbedtls_ssl_get_ciphersuite((mbedtls_ssl_context *)info->internals));
}

static size_t WriteBody(char *data, size_t size, size_t count, void *user)
{
    Sink  *sink = user;
    size_t bytes = size * count;

    NoteCipher();

    // A file takes only its own bytes: the whole of it (200), or the rest after a try that broke
    // off (206). Anything else (an error page, or the whole file again) isn't written.
    if (sink->file != NULL && !sink->started)
    {
        long code = 0;
        curl_easy_getinfo(s_curl, CURLINFO_RESPONSE_CODE, &code);
        sink->started = true;
        if (code != (sink->resumeFrom > 0 ? 206 : 200))
        {
            sink->refused = true;
            return 0;               // stops the transfer
        }
    }
    if (sink->used + bytes > sink->limit)
    {
        sink->overflow = true;
        return 0;                   // stops the transfer
    }
    if (sink->file != NULL)
    {
        if (fwrite(data, 1, bytes, sink->file) != bytes)
        {
            sink->failed = true;
            return 0;
        }
        UpdateSha256_Add(sink->sha, data, bytes);
        s_zipBytes = sink->used + (u32)bytes;
    }
    else
        memcpy((sink->memory != NULL ? sink->memory : s_buffer) + sink->used, data, bytes);
    sink->used += (u32)bytes;
    return bytes;
}

// curl's hook for each new connection's TLS settings (mbedTLS's config).
static CURLcode TlsSetup(CURL *curl, void *config, void *user)
{
    (void)curl;
    (void)user;
    if (!s_anyCipher)
        mbedtls_ssl_conf_ciphersuites(config, CIPHERS);
    mbedtls_ssl_conf_curves(config, CURVES);
    return CURLE_OK;
}

static int KeepGoing(void *user, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
    (void)user; (void)a; (void)b; (void)c; (void)d;
    return s_abort ? 1 : 0;
}

static void NetReset(void)
{
    memset(&s_net, 0, sizeof(s_net));
    s_cipher[0] = '\0';
    s_net.startMs = osGetTime();
}

// Adds the last request's times to s_net.
static void NetNote(CURL *curl)
{
    curl_off_t lookup = 0, connect = 0, tls = 0, pre = 0, start = 0, total = 0, bytes = 0;
    long       connections = 0;

    curl_easy_getinfo(curl, CURLINFO_NAMELOOKUP_TIME_T, &lookup);
    curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME_T, &connect);
    curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME_T, &tls);
    curl_easy_getinfo(curl, CURLINFO_PRETRANSFER_TIME_T, &pre);
    curl_easy_getinfo(curl, CURLINFO_STARTTRANSFER_TIME_T, &start);
    curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME_T, &total);
    curl_easy_getinfo(curl, CURLINFO_SIZE_DOWNLOAD_T, &bytes);
    curl_easy_getinfo(curl, CURLINFO_NUM_CONNECTS, &connections);
    s_net.requests++;
    s_net.connections += (u32)connections;
    s_net.bytes += (u64)bytes;
    s_net.lookupUs += (u64)lookup;
    if (connect > lookup)
        s_net.connectUs += (u64)(connect - lookup);
    if (tls > connect)
        s_net.tlsUs += (u64)(tls - connect);
    curl_off_t sent = pre > tls ? pre : tls > connect ? tls : connect;      // (the request going out)
    if (start > sent)
        s_net.waitUs += (u64)(start - sent);
    if (total > start)
        s_net.receiveUs += (u64)(total - start);
}

// A line of update.log on what the requests since NetReset took.
static void NetLog(const char *what, int files)
{
    FILE *log = fopen(LOG_PATH, "a");
    if (log == NULL)
        return;
    fprintf(log, "%s: %d file%s in %llu ms, %lu requests (%lu tried again), %lu new connections, %llu KB; name lookups %llu ms, connecting "
            "%llu ms, TLS handshakes %llu ms (%s), waiting for answers %llu ms, receiving %llu ms, saving on the SD card %llu ms "
            "(waited for it %llu ms)\n",
            what, files, files == 1 ? "" : "s", (unsigned long long)(osGetTime() - s_net.startMs), (unsigned long)s_net.requests,
            (unsigned long)s_net.retries,
            (unsigned long)s_net.connections, (unsigned long long)(s_net.bytes / 1024), (unsigned long long)(s_net.lookupUs / 1000),
            (unsigned long long)(s_net.connectUs / 1000), (unsigned long long)(s_net.tlsUs / 1000),
            s_cipher[0] != '\0' ? s_cipher : "not known", (unsigned long long)(s_net.waitUs / 1000), (unsigned long long)(s_net.receiveUs / 1000),
            (unsigned long long)s_net.saveMs, (unsigned long long)s_net.sdWaitMs);
    fclose(log);
}

// Keeps the Wi-Fi to the internet connection while files come (as ftpd does): StreetPass, SpotPass
// and the other background jobs wait instead of using or switching it. Nothing if it can't be had.
static void WifiBusy(bool busy)
{
    if (busy && !s_wifiHeld && R_SUCCEEDED(ndmuInit()))
    {
        s_wifiHeld = R_SUCCEEDED(NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE));
        if (s_wifiHeld)
            NDMU_LockState();
        else
            ndmuExit();
    }
    else if (!busy && s_wifiHeld)
    {
        NDMU_UnlockState();
        NDMU_LeaveExclusiveState();
        ndmuExit();
        s_wifiHeld = false;
    }
}

// Whether a request that failed is worth another try: the network dropped it, it timed out or
// stalled, or GitHub's server was briefly unwell. Not a refusal, a missing file or a full card.
static bool TryAgain(CURLcode result, long code)
{
    switch (result)
    {
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_CONNECT:
    case CURLE_PARTIAL_FILE:
    case CURLE_OPERATION_TIMEDOUT:          // ("SSL connection timeout", "Operation too slow")
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_GOT_NOTHING:                 // ("Empty reply from server")
    case CURLE_SEND_ERROR:
    case CURLE_RECV_ERROR:
        return true;
    case CURLE_OK:
        return code == 500 || code == 502 || code == 503 || code == 504;
    default:
        return false;
    }
}

// A line of update.log on a request that's tried again (the first RETRY_LOG_MOST since NetReset).
static void NoteRetry(const char *url, int tries, CURLcode result, long code, const char *error)
{
    s_net.retries++;
    if (s_net.retries > RETRY_LOG_MOST)
        return;
    FILE *log = fopen(LOG_PATH, "a");
    if (log == NULL)
        return;
    size_t length = strlen(url);
    fprintf(log, "try %d of %d failed, %s%s: result %d, http %ld, error \"%s\"\n", tries, TRIES, length > 60 ? "..." : "",
            url + (length > 60 ? length - 60 : 0), (int)result, code, error);
    fclose(log);
}

static CURLcode Perform(const char *url, Sink *sink, long seconds, int tries, long *code, char *error);

// Fetches url into the sink; status gets the HTTP status and error curl's message. A request the
// network drops is tried again (TRIES in all, a pause between them); a file carries on from the
// bytes it already has where the server allows.
static Result Http(const char *url, Sink *sink, long seconds, u32 *status, char *error)
{
    long     code = 0;
    CURLcode result = CURLE_OK;

    for (int tries = 1; ; tries++)
    {
        code = 0;
        error[0] = '\0';
        if (sink->file == NULL)
            sink->used = 0;             // (in memory: it starts over)
        sink->resumeFrom = sink->file != NULL ? sink->used : 0;
        sink->started = sink->refused = false;
        result = Perform(url, sink, seconds, tries, &code, error);
        if (result == CURLE_FAILED_INIT)
            return ERROR_NO_CURL;
        if (sink->overflow || sink->failed || s_abort)
            break;

        bool now = false, again;
        if (result == CURLE_SSL_CONNECT_ERROR && !s_anyCipher && sink->used == 0)
            s_anyCipher = now = again = true;   // (GitHub took none of CIPHERS: try with all)
        else if (sink->refused && sink->resumeFrom > 0 && code == 200)
        {
            // The server sent the whole file again instead of the rest: start the file over.
            fflush(sink->file);
            fseek(sink->file, 0, SEEK_SET);
            UpdateSha256_Start(sink->sha);
            sink->used = 0;
            now = again = true;
        }
        else if (sink->file != NULL && sink->used >= sink->limit)
            again = false;              // (it's all here: the size and hash checks decide)
        else
            again = TryAgain(sink->refused ? CURLE_OK : result, code);
        if (!again || tries >= TRIES)
            break;
        NoteRetry(url, tries, result, code, error);
        for (u64 until = osGetTime() + (now ? 0 : (u64)RETRY_WAIT_MS << (tries - 1)); osGetTime() < until && !s_abort; )
            svcSleepThread(50000000LL);
    }

    *status = (u32)code;
    if (sink->overflow)
        return ERROR_TOO_BIG;
    if (sink->failed)
        return ERROR_WRITE;
    if (sink->refused)
        return ERROR_BAD_STATUS;
    if (result != CURLE_OK)
        return ERROR_CURL(result);
    if (code != 200 && !(code == 206 && sink->resumeFrom > 0))
        return ERROR_BAD_STATUS;
    return 0;
}

// One try of a request: curl's result, the HTTP status in *code.
static CURLcode Perform(const char *url, Sink *sink, long seconds, int tries, long *code, char *error)
{
    if (s_curl == NULL)
        s_curl = curl_easy_init();
    else
        curl_easy_reset(s_curl);        // (the options go; its connections, name lookups and TLS sessions stay)
    CURL *curl = s_curl;
    if (curl == NULL)
        return CURLE_FAILED_INIT;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, sink);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "3DS-Achievements");      // GitHub requires one
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, CONNECT_SECONDS);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, seconds);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);                // nothing at all for STALL_SECONDS
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, STALL_SECONDS);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);                 // no certificate list on the card
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, KeepGoing);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");             // gzip: GitHub sends text files a fifth the size
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, RECEIVE_BUFFER);
    curl_easy_setopt(curl, CURLOPT_DNS_CACHE_TIMEOUT, 600L);
    curl_easy_setopt(curl, CURLOPT_SSL_CTX_FUNCTION, TlsSetup);
    if (tries > 1)
        curl_easy_setopt(curl, CURLOPT_FRESH_CONNECT, 1L);          // (not one the network may have dropped)
    if (sink->resumeFrom > 0)
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)sink->resumeFrom);

    CURLcode result = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, code);
    NetNote(curl);
    return result;
}

// Fetches url into memory (capacity bytes, with room for a '\0' after it).
static Result HttpGetInto(const char *url, u8 *memory, u32 capacity, u32 *size, u32 *status, char *error)
{
    Sink   sink = { 0, capacity - 1, false, NULL, NULL, false, memory };
    Result res = Http(url, &sink, TRANSFER_SECONDS, status, error);

    *size = R_SUCCEEDED(res) ? sink.used : 0;
    return res;
}

// The same into s_buffer.
static Result HttpGet(const char *url, u32 *size, u32 *status, char *error)
{
    return HttpGetInto(url, s_buffer, BUFFER_SIZE, size, status, error);
}

static bool FileExists(const char *path);
static void FilePath(const UpdateFile *f, const char *suffix, char *path, size_t capacity);

// Whether the card's copy of f is the file GitHub lists (read whole into s_buffer, its Git ID
// worked out).
static bool SameAsCard(const UpdateFile *f)
{
    char path[80];
    FilePath(f, "", path, sizeof(path));
    FILE *file = fopen(path, "rb");
    if (file == NULL)
        return false;
    setvbuf(file, NULL, _IONBF, 0);     // (read straight into s_buffer: one request, not one a KB)
    size_t size = fread(s_buffer, 1, BUFFER_SIZE, file);
    fclose(file);
    return size == f->size && UpdateTree_Matches(s_buffer, (uint32_t)size, f->sha);
}

static void CheckThread(void *arg)
{
    u32 size;

    (void)arg;
    WifiBusy(true);
    NetReset();
    s_checkResult = HttpGet(TREE_URL, &size, &s_checkStatus, s_error);
    s_checkSize = size;
    if (R_SUCCEEDED(s_checkResult))
    {
        s_buffer[size] = '\0';
        s_checkParsed = UpdateTree_Parse((const char *)s_buffer, s_files, UPDATE_MAX_FILES);
        s_fileCount = s_checkParsed > 0 ? s_checkParsed : 0;
    }

    // The store's files are compared with the card's copies themselves (they also come in the
    // release zip, which doesn't note them in versions.txt), and so is each game's title.smdh
    // (earlier apps and the tracker wrote the installed game's there, also not in versions.txt).
    for (int i = 0; i < s_fileCount && !s_abort; i++)
        if (s_files[i].store || strcmp(s_files[i].name, "title.smdh") == 0)
            s_files[i].wanted = !SameAsCard(&s_files[i]);

    // Then whether there's a newer app.
    if (!s_abort)
    {
        s_releaseResult = HttpGet(RELEASE_URL, &size, &s_releaseStatus, s_releaseError);
        if (R_SUCCEEDED(s_releaseResult))
        {
            s_buffer[size] = '\0';
            s_releaseParsed = UpdateRelease_Parse((const char *)s_buffer, DOWNLOAD_PREFIX, &s_release);
            s_appNewer = s_releaseParsed && UpdateRelease_Compare(s_release.version, APP_VERSION) > 0;
        }
    }
    WifiBusy(false);
    s_state = STATE_CHECKED;
}

// Where the running .3dsx is: what the Homebrew Launcher passed, if it's a .3dsx on the SD
// card, else the usual place if there's one there.
static void FindAppPath(const char *path)
{
    size_t length = path != NULL ? strlen(path) : 0;

    s_appPath[0] = '\0';
    if (length > 11 && length < sizeof(s_appPath) && strncmp(path, "sdmc:/", 6) == 0 &&
        strcasecmp(path + length - 5, ".3dsx") == 0 && FileExists(path))
        strcpy(s_appPath, path);
    else if (FileExists(APP_3DSX_PATH))
        strcpy(s_appPath, APP_3DSX_PATH);
}

const char *Update_AppVersion(void)
{
    return APP_VERSION;
}

// Sets up what the checks and downloads need (each part once): sockets, the TLS library's random
// numbers, curl. 0, or what failed.
static Result Setup(void)
{
    Result res;

    if (s_socBuffer == NULL)
        s_socBuffer = memalign(0x1000, SOC_BUFFER_SIZE);
    if (s_socBuffer == NULL)
        return ERROR_NO_MEMORY;
    if (!s_socReady)
    {
        if (R_FAILED(res = socInit(s_socBuffer, SOC_BUFFER_SIZE)))
            return res;
        s_socReady = true;
    }
    if (!s_sslReady)
    {
        if (R_FAILED(res = sslcInit(0)))    // the TLS library's random numbers come from here
            return res;
        s_sslReady = true;
    }
    if (!s_curlReady)
    {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
            return ERROR_NO_CURL;
        s_curlReady = true;
    }
    return 0;
}

// Starts CheckThread, forgetting what the last check found.
static Result StartCheck(void)
{
    s32 priority = 0x30;

    s_fileCount = 0;
    s_checkParsed = 0;
    s_checkResult = 0;
    s_checkStatus = s_checkSize = 0;
    s_error[0] = '\0';
    memset(&s_release, 0, sizeof(s_release));
    s_releaseParsed = s_appNewer = false;
    s_releaseResult = 0;
    s_releaseStatus = 0;
    s_releaseError[0] = '\0';

    s_state = STATE_CHECKING;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    s_thread = threadCreate(CheckThread, NULL, STACK_SIZE, priority + 1, -2, false);
    if (s_thread == NULL)
    {
        s_state = STATE_REPORTED;
        return ERROR_THREAD;
    }
    return 0;
}

void Update_Start(const char *appPath)
{
    if (envIsHomebrew())
        FindAppPath(appPath);
    if (R_SUCCEEDED(Setup()))
        StartCheck();
}

Result Update_Check(void)
{
    if (s_state == STATE_CHECKING || s_state == STATE_CHECKED)
        return 0;                   // (one's running, or done and not reported yet: Update_Poll reports it)
    Result res = Setup();
    return R_SUCCEEDED(res) ? StartCheck() : res;
}

bool Update_Checking(void)
{
    return s_state == STATE_CHECKING || s_state == STATE_CHECKED;
}

Result Update_CheckResult(u32 *status)
{
    // The tree first (games and the store), then the release (the app).
    if (R_FAILED(s_checkResult))
    {
        *status = s_checkStatus;
        return s_checkResult;
    }
    *status = s_releaseStatus;
    return s_releaseResult;
}

// Where f goes on the card: the store's files in /achievements/store, a game's in its folder in
// /achievements/games (achievements.h's ACHIEVEMENTS_GAMES), wherever the repository lists it.
static void FileFolder(const UpdateFile *f, char *folder, size_t capacity)
{
    if (f->store)
        snprintf(folder, capacity, DIRECTORY "/" UPDATE_STORE_FOLDER);
    else
        snprintf(folder, capacity, ACHIEVEMENTS_GAMES "/%.16s", f->titleId);
}

static void FilePath(const UpdateFile *f, const char *suffix, char *path, size_t capacity)
{
    char folder[40];
    FileFolder(f, folder, sizeof(folder));
    snprintf(path, capacity, "%s/%.23s%s", folder, f->name, suffix);
}

static bool FileExists(const char *path)
{
    struct stat info;
    return stat(path, &info) == 0;
}

// True if versions.txt says the card has this exact version of the file.
// versions.txt into s_versions, the first time it's wanted (afterwards s_versions is what the card
// has, written by SaveVersions).
static void ReadVersions(void)
{
    if (s_versionsRead)
        return;
    s_versionsRead = true;
    s_versionsUsed = 0;
    FILE *file = fopen(VERSIONS_PATH, "rb");
    if (file != NULL)
    {
        setvbuf(file, NULL, _IONBF, 0);
        s_versionsUsed = fread(s_versions, 1, sizeof(s_versions) - 1, file);
        fclose(file);
    }
    s_versions[s_versionsUsed] = '\0';
}

// The next line of s_versions from *at that starts with prefix (at moves past it), or NULL.
static char *VersionLine(const char *prefix, char **at)
{
    const size_t n = strlen(prefix);
    char *const  end = s_versions + s_versionsUsed;
    while (*at < end)
    {
        char *line = *at, *newline = memchr(line, '\n', (size_t)(end - line));
        *at = newline != NULL ? newline + 1 : end;
        if ((size_t)(*at - line) >= n && strncmp(line, prefix, n) == 0)
            return line;
    }
    return NULL;
}

static bool VersionMatches(const UpdateFile *f)
{
    char prefix[40];
    snprintf(prefix, sizeof(prefix), "%.16s/%.15s ", f->titleId, f->name);
    ReadVersions();
    char *at = s_versions, *line;
    while ((line = VersionLine(prefix, &at)) != NULL)
    {
        const char  *sha = line + strlen(prefix);
        const size_t length = strcspn(sha, "\r\n");
        if (length == strlen(f->sha) && strncmp(sha, f->sha, length) == 0)
            return true;
    }
    return false;
}

// Notes that the card now has this version (in place of any older line for the file).
static void SaveVersion(const UpdateFile *f)
{
    char prefix[40], *at, *line;
    snprintf(prefix, sizeof(prefix), "%.16s/%.15s ", f->titleId, f->name);
    ReadVersions();
    at = s_versions;
    while ((line = VersionLine(prefix, &at)) != NULL)
    {
        const size_t length = (size_t)(at - line);
        memmove(line, at, (size_t)(s_versions + s_versionsUsed - at));
        s_versionsUsed -= length;
        at = line;
    }
    if (s_versionsUsed > 0 && s_versions[s_versionsUsed - 1] != '\n' && s_versionsUsed + 1 < sizeof(s_versions))
        s_versions[s_versionsUsed++] = '\n';
    const size_t room = sizeof(s_versions) - s_versionsUsed;
    const int    n = snprintf(s_versions + s_versionsUsed, room, "%s%s\n", prefix, f->sha);
    if (n > 0 && (size_t)n < room)
        s_versionsUsed += (size_t)n;
    s_versions[s_versionsUsed] = '\0';            // (full: that file is fetched again next time)
    s_versionsChanged = true;
}

// Writes versions.txt if s_versions changed: beside it, then in its place.
static void SaveVersions(void)
{
    if (!s_versionsChanged)
        return;
    FILE *file = fopen(VERSIONS_PATH ".tmp", "wb");
    if (file == NULL)
        return;
    bool written = fwrite(s_versions, 1, s_versionsUsed, file) == s_versionsUsed;
    written = fclose(file) == 0 && written;
    if (!written)
    {
        remove(VERSIONS_PATH ".tmp");
        return;
    }
    remove(VERSIONS_PATH);
    if (rename(VERSIONS_PATH ".tmp", VERSIONS_PATH) == 0)
        s_versionsChanged = false;
}

bool Update_Poll(int *newGames, int *updatedGames, int *storeFiles, const char **appVersion)
{
    if (s_state != STATE_CHECKED)
        return false;
    s_state = STATE_REPORTED;
    threadJoin(s_thread, U64_MAX);
    threadFree(s_thread);
    s_thread = NULL;

    *appVersion = s_appNewer ? s_release.version : NULL;
    *newGames = *updatedGames = *storeFiles = 0;
    for (int i = 0; i < s_fileCount; i++)
    {
        char path[80];
        FilePath(&s_files[i], "", path, sizeof(path));
        if (s_files[i].store)
            *storeFiles += s_files[i].wanted ? 1 : 0;       // (already compared: CheckThread)
        else if (strcmp(s_files[i].name, "title.smdh") != 0)    // (title.smdh: compared in CheckThread)
            s_files[i].wanted = !FileExists(path) || !VersionMatches(&s_files[i]);
    }

    // Count games, not files. Another release of a game (a folder with only a
    // version.txt) isn't a game of its own: it counts as an update, and only if
    // nothing else does (its game may be new or updated in the same download).
    bool releaseWanted = false;
    for (int i = 0; i < s_fileCount; i++)
    {
        bool first = s_files[i].wanted && !s_files[i].store;
        for (int j = 0; j < i && first; j++)
            if (s_files[j].wanted && strcmp(s_files[j].titleId, s_files[i].titleId) == 0)
                first = false;
        if (!first)
            continue;

        bool hasDefinitions = false;
        for (int j = 0; j < s_fileCount; j++)
            if (strcmp(s_files[j].titleId, s_files[i].titleId) == 0 && strcmp(s_files[j].name, "definitions.txt") == 0)
                hasDefinitions = true;
        if (!hasDefinitions)
        {
            releaseWanted = true;
            continue;
        }

        char path[64];
        snprintf(path, sizeof(path), ACHIEVEMENTS_GAMES "/%.16s/definitions.txt", s_files[i].titleId);
        if (FileExists(path))
            (*updatedGames)++;
        else
            (*newGames)++;
    }
    if (releaseWanted && *newGames + *updatedGames == 0)
        *updatedGames = 1;

    FILE *log = fopen(LOG_PATH, "w");
    if (log != NULL)
    {
        int wanted = 0;
        for (int i = 0; i < s_fileCount; i++)
            wanted += s_files[i].wanted ? 1 : 0;
        fprintf(log, "check: result %08lX, http %lu, %lu bytes, %d files listed, %d to download, %d new games, %d updated, "
                "%d store files, error \"%s\"\n",
                (unsigned long)s_checkResult, (unsigned long)s_checkStatus, (unsigned long)s_checkSize, s_checkParsed, wanted,
                *newGames, *updatedGames, *storeFiles, s_error);
        fprintf(log, "release: result %08lX, http %lu, %s, latest %s, this app %s (%s), %s, error \"%s\"\n",
                (unsigned long)(u32)s_releaseResult, (unsigned long)s_releaseStatus, s_releaseParsed ? "read" : "not read",
                s_releaseParsed ? s_release.version : "?", APP_VERSION,
                !envIsHomebrew() ? "CIA" : s_appPath[0] != '\0' ? s_appPath : ".3dsx, path unknown",
                s_appNewer ? "update offered" : "no update", s_releaseError);
        fclose(log);
    }
    NetLog("check", s_checkParsed > 0 ? s_checkParsed : 0);
    return true;
}

static Result SaveFile(const UpdateFile *f, const u8 *data, u32 size);

// Fetches one file into memory of its own (*data, freed by whoever saves it) and checks it is the
// file GitHub lists.
static Result FetchFile(const UpdateFile *f, u8 **data, u32 *size)
{
    char url[160];

    *data = malloc((size_t)f->size + 1);
    if (*data == NULL)
        return ERROR_NO_MEMORY;
    // The repository's path: achievements/store/<name>, achievements/games/<TitleID>/<name>, or a
    // game's folder as the repository had them before (achievements/<TitleID>/<name>).
    snprintf(url, sizeof(url), RAW_URL "%s/%.16s/%.23s", f->store || f->legacy ? "" : "/games", f->titleId, f->name);
    Result res = HttpGetInto(url, *data, f->size + 1, size, &s_checkStatus, s_error);
    if (res == ERROR_TOO_BIG)
        res = ERROR_MISMATCH;               // (bigger than GitHub lists: a copy still catching up)
    if (R_SUCCEEDED(res) && (*size != f->size || !UpdateTree_Matches(*data, *size, f->sha)))
        res = ERROR_MISMATCH;
    if (R_FAILED(res))
    {
        free(*data);
        *data = NULL;
    }
    return res;
}

// Puts a downloaded file in place: written beside it, then renamed over it.
static Result SaveFile(const UpdateFile *f, const u8 *data, u32 size)
{
    char path[80], temporary[88], folder[40];

    if (!f->store)
        mkdir(ACHIEVEMENTS_GAMES, 0777);
    FileFolder(f, folder, sizeof(folder));
    mkdir(folder, 0777);
    FilePath(f, "", path, sizeof(path));
    FilePath(f, ".tmp", temporary, sizeof(temporary));

    FILE *file = fopen(temporary, "wb");
    if (file == NULL)
        return ERROR_WRITE;
    setvbuf(file, NULL, _IOFBF, FILE_BUFFER);     // (written in big pieces, not a KB at a time)
    bool written = fwrite(data, 1, size, file) == size;
    written = fclose(file) == 0 && written;
    if (!written)
    {
        remove(temporary);
        return ERROR_WRITE;
    }
    remove(path);
    if (rename(temporary, path) != 0)
        return ERROR_WRITE;
    if (!f->store)
        SaveVersion(f);
    return 0;
}

// Files are saved on a thread of their own while the next ones download: on the SD card a new
// folder costs about a second, and now and then a write stalls for several, time the downloads
// used to wait out. The queue holds the files fetched and not yet saved (each with its memory).
typedef struct
{
    UpdateFile *file;
    u8         *data;
    u32         size;
} Pending;

static Pending         s_queue[QUEUE_MOST];
static int             s_queueFirst, s_queueCount;
static u32             s_queueBytes;
static bool            s_queueClosed;                  // no more files will come
static LightLock       s_queueLock;
static CondVar         s_queueChanged;
static Result          s_saveResult;                   // the first file that couldn't be saved
static volatile int    s_saveFailedInARow;

static void NoteFailure(const UpdateFile *f, const char *what, Result res, u32 status, const char *error)
{
    FILE *log = fopen(LOG_PATH, "a");
    if (log != NULL)
    {
        fprintf(log, "%s %.16s/%.23s: result %08lX, http %lu, error \"%s\"\n", what, f->titleId, f->name, (unsigned long)(u32)res,
                (unsigned long)status, error);
        fclose(log);
    }
}

// Saves one fetched file and frees its memory (on the saver thread, or the download thread
// when there's no saver).
static void SaveFetched(const Pending *p)
{
    const u64 start = osGetTime();
    Result    res = s_abort ? ERROR_WRITE : SaveFile(p->file, p->data, p->size);
    s_net.saveMs += osGetTime() - start;
    free(p->data);
    if (R_FAILED(res))
    {
        if (!s_abort)
            NoteFailure(p->file, "save", res, 0, "");
        if (R_SUCCEEDED(s_saveResult))
            s_saveResult = res;
        s_saveFailedInARow++;
        return;
    }
    s_saveFailedInARow = 0;
    p->file->wanted = false;
    s_downloadDone++;
}

static void SaverThread(void *arg)
{
    u64 savedAt = osGetTime();

    (void)arg;
    for (;;)
    {
        LightLock_Lock(&s_queueLock);
        while (s_queueCount == 0 && !s_queueClosed)
            CondVar_Wait(&s_queueChanged, &s_queueLock);
        if (s_queueCount == 0)
        {
            LightLock_Unlock(&s_queueLock);
            return;
        }
        Pending p = s_queue[s_queueFirst];
        LightLock_Unlock(&s_queueLock);

        SaveFetched(&p);
        if (osGetTime() - savedAt >= VERSIONS_SAVE_MS)
        {
            SaveVersions();
            savedAt = osGetTime();
        }

        LightLock_Lock(&s_queueLock);           // (it counted against the queue until saved)
        s_queueFirst = (s_queueFirst + 1) % QUEUE_MOST;
        s_queueCount--;
        s_queueBytes -= p.size;
        CondVar_Broadcast(&s_queueChanged);
        LightLock_Unlock(&s_queueLock);
    }
}

// Hands a fetched file to the saver, first waiting while the queue is full.
static void Enqueue(UpdateFile *f, u8 *data, u32 size)
{
    const u64 start = osGetTime();

    LightLock_Lock(&s_queueLock);
    while (s_queueCount > 0 && (s_queueCount == QUEUE_MOST || s_queueBytes + size > QUEUE_BYTES))
        CondVar_Wait(&s_queueChanged, &s_queueLock);
    s_queue[(s_queueFirst + s_queueCount) % QUEUE_MOST] = (Pending){ f, data, size };
    s_queueCount++;
    s_queueBytes += size;
    CondVar_Broadcast(&s_queueChanged);
    LightLock_Unlock(&s_queueLock);
    s_net.sdWaitMs += osGetTime() - start;
}

static void DownloadThread(void *arg)
{
    (void)arg;
    s_downloadResult = s_saveResult = 0;
    s_saveFailedInARow = 0;
    s_queueFirst = s_queueCount = 0;
    s_queueBytes = 0;
    s_queueClosed = false;
    LightLock_Init(&s_queueLock);
    CondVar_Init(&s_queueChanged);
    WifiBusy(true);
    NetReset();

    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    Thread saver = threadCreate(SaverThread, NULL, SAVER_STACK, priority, -2, false);
    Result fetchResult = 0;
    int    failedInARow = 0;
    for (int i = 0; i < s_fileCount && !s_abort && failedInARow < GIVE_UP_AFTER && s_saveFailedInARow < GIVE_UP_AFTER; i++)
    {
        if (!s_files[i].wanted)
            continue;
        u8    *data = NULL;
        u32    size = 0;
        Result res = FetchFile(&s_files[i], &data, &size);
        if (R_FAILED(res))
        {
            NoteFailure(&s_files[i], "download", res, s_checkStatus, s_error);
            if (R_SUCCEEDED(fetchResult))
                fetchResult = res;          // (the first problem; the other files still come)
            failedInARow++;
            continue;
        }
        failedInARow = 0;
        if (saver != NULL)
            Enqueue(&s_files[i], data, size);
        else
        {
            const Pending p = { &s_files[i], data, size };
            SaveFetched(&p);                // (no thread for it: saved here, as before)
        }
    }

    // The last files are saved before the download counts as done.
    if (saver != NULL)
    {
        const u64 start = osGetTime();
        LightLock_Lock(&s_queueLock);
        s_queueClosed = true;
        CondVar_Broadcast(&s_queueChanged);
        LightLock_Unlock(&s_queueLock);
        threadJoin(saver, U64_MAX);
        threadFree(saver);
        s_net.sdWaitMs += osGetTime() - start;
    }
    s_downloadResult = R_FAILED(fetchResult) ? fetchResult : s_saveResult;
    SaveVersions();
    WifiBusy(false);
    NetLog("download", s_downloadDone);
    s_downloadFinished = true;
}

Result Update_Download(void (*progress)(int done, int total))
{
    s32 priority = 0x30;
    int total = 0;

    for (int i = 0; i < s_fileCount; i++)
        total += s_files[i].wanted ? 1 : 0;

    s_downloadDone = 0;
    s_downloadFinished = false;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    s_thread = threadCreate(DownloadThread, NULL, STACK_SIZE, priority + 1, -2, false);
    if (s_thread == NULL)
        return ERROR_THREAD;

    // Drawn again only when a file is done: drawing every frame took the download's CPU time.
    int shown = -1;
    while (!s_downloadFinished)
    {
        const int done = s_downloadDone;
        if (done != shown)
        {
            shown = done;
            progress(done, total);          // draws a frame, so this waits for the screen
        }
        else
            svcSleepThread(IDLE_NS);
    }

    threadJoin(s_thread, U64_MAX);
    threadFree(s_thread);
    s_thread = NULL;
    return s_downloadResult;
}

// ---- The app's own update

static void AppLog(const char *format, ...) __attribute__((format(printf, 1, 2)));

static void AppLog(const char *format, ...)
{
    va_list arguments;
    FILE   *log = fopen(LOG_PATH, "a");

    if (log == NULL)
        return;
    va_start(arguments, format);
    vfprintf(log, format, arguments);
    va_end(arguments);
    fputc('\n', log);
    fclose(log);
}

static bool WriteToFile(void *user, const void *data, size_t size)
{
    return fwrite(data, 1, size, (FILE *)user) == size;
}

// Unpacks the entry to path + ".tmp", checked; nothing is left behind if it fails.
static Result ExtractBeside(FILE *zip, const UpdateZipEntry *entry, const char *path)
{
    char temporary[PATH_CAPACITY + 8];

    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    FILE *file = fopen(temporary, "wb");
    if (file == NULL)
        return ERROR_WRITE;
    setvbuf(file, NULL, _IOFBF, FILE_BUFFER);
    int  result = UpdateZip_Extract(zip, entry, WriteToFile, file);
    bool closed = fclose(file) == 0;
    if (result == 0 && !closed)
        result = UPDATE_ZIP_WRITE;
    if (result != 0)
    {
        remove(temporary);
        return result == UPDATE_ZIP_WRITE ? ERROR_WRITE : ERROR_ZIP(result);
    }
    return 0;
}

// Puts path + ".tmp" in place of path. The old file is only deleted once the new one is in
// place, and is put back if that fails.
static Result Replace(const char *path)
{
    char temporary[PATH_CAPACITY + 8], old[PATH_CAPACITY + 8];

    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    snprintf(old, sizeof(old), "%s.old", path);
    remove(old);
    bool had = FileExists(path);
    if (had && rename(path, old) != 0)
    {
        remove(temporary);
        return ERROR_WRITE;
    }
    if (rename(temporary, path) != 0)
    {
        if (had)
            rename(old, path);
        remove(temporary);
        return ERROR_WRITE;
    }
    remove(old);
    return 0;
}

// Installs the CIA in the zip over the app's own (on the SD card). It's taken out of the zip
// first (checked against the zip's CRC), then handed to the system the way FBI and
// Universal-Updater do it: from a file, in page-aligned 128 KB blocks. (Handing it the zip's
// output straight away, in uneven pieces from an unaligned buffer, failed on hardware in 1.4.0
// to 2.0.1: every CIA update ended in E0000004.) The system only takes the new app once it's
// all there; anything wrong before then cancels it and leaves the old app. update.log gets
// the system's own result and how far it got.
static Result InstallCia(FILE *zip, const UpdateZipEntry *entry)
{
    const char *stage = "unpack";
    u64         offset = 0, installed = 0;
    u16         installedVersion = 0;
    bool        haveInstalled = false;

    Result res = ExtractBeside(zip, entry, APP_CIA_PATH);
    FILE  *file = R_SUCCEEDED(res) ? fopen(APP_CIA_PATH ".tmp", "rb") : NULL;
    u8    *block = R_SUCCEEDED(res) ? memalign(0x1000, CIA_BLOCK) : NULL;
    if (file != NULL)
        setvbuf(file, NULL, _IONBF, 0);             // (each block read straight into it)
    if (R_SUCCEEDED(res) && (file == NULL || block == NULL))
        res = file == NULL ? ERROR_WRITE : ERROR_NO_MEMORY;

    if (R_SUCCEEDED(res))
    {
        stage = "am";
        res = amInit();
    }
    if (R_SUCCEEDED(res))
    {
        u64           self = 0;
        AM_TitleInfo  title;
        if (R_SUCCEEDED(APT_GetProgramID(&self)) && R_SUCCEEDED(AM_GetTitleInfo(MEDIATYPE_SD, 1, &self, &title)))
        {
            installed = title.titleID;
            installedVersion = title.version;
            haveInstalled = true;
        }

        Handle handle;
        stage = "start";
        res = AM_StartCiaInstall(MEDIATYPE_SD, &handle);
        if (R_SUCCEEDED(res))
        {
            stage = "write";
            size_t got;
            while (R_SUCCEEDED(res) && (got = fread(block, 1, CIA_BLOCK, file)) > 0)
            {
                u32 written = 0;
                res = FSFILE_Write(handle, &written, offset, block, (u32)got, 0);
                if (R_SUCCEEDED(res) && written != got)
                    res = ERROR_WRITE;
                if (R_SUCCEEDED(res))
                    offset += got;
            }
            if (R_SUCCEEDED(res) && (ferror(file) || offset != entry->size))
                res = ERROR_WRITE;
            if (R_SUCCEEDED(res))
            {
                stage = "finish";
                res = AM_FinishCiaInstall(handle);
            }
            else
                AM_CancelCIAInstall(handle);
        }
        amExit();
    }

    if (file != NULL)
        fclose(file);
    free(block);
    remove(APP_CIA_PATH ".tmp");
    if (haveInstalled)
        AppLog("cia install: %s, result %08lX, %llu of %lu bytes written, installed %016llX version %u",
               R_SUCCEEDED(res) ? "done" : stage, (unsigned long)(u32)res, (unsigned long long)offset,
               (unsigned long)entry->size, (unsigned long long)installed, installedVersion);
    else
        AppLog("cia install: %s, result %08lX, %llu of %lu bytes written, installed version unknown",
               R_SUCCEEDED(res) ? "done" : stage, (unsigned long)(u32)res, (unsigned long long)offset,
               (unsigned long)entry->size);
    return res;
}

// Takes the store's files (STORE_PREFIX) out of a release zip, each one that differs from the
// SD card's written beside it and put in its place. *found: how many the zip has, *updated:
// how many were written. Keeps going past a failure; returns the first.
static Result ExtractStoreFiles(FILE *zip, int *found, int *updated)
{
    static UpdateZipItem items[STORE_MOST];
    Result res = 0;

    *found = *updated = 0;
    int count = UpdateZip_List(zip, STORE_PREFIX, items, STORE_MOST);
    if (count < 0)
        return ERROR_ZIP(UPDATE_ZIP_FORMAT);
    *found = count;
    mkdir(STORE_DIR, 0777);
    for (int i = 0; i < count; i++)
    {
        // Only a store file's name, right in the store's folder.
        const char *name = items[i].name + strlen(STORE_PREFIX);
        char path[PATH_CAPACITY];
        snprintf(path, sizeof(path), STORE_DIR "/%s", name);
        if (!UpdateTree_StoreName(name) || UpdateZip_Same(path, &items[i].entry))
            continue;
        Result one = ExtractBeside(zip, &items[i].entry, path);
        if (R_SUCCEEDED(one))
            one = Replace(path);
        if (R_SUCCEEDED(one))
            (*updated)++;
        else if (R_SUCCEEDED(res))
            res = one;
    }
    return res;
}

// Takes the tracker and the app out of the downloaded zip. New copies are written beside the
// old files and checked first; then the tracker is replaced, then the app. In that order a
// failure halfway leaves an old app, which offers the update again next time.
static Result InstallFromZip(void)
{
    const bool      homebrew = envIsHomebrew();
    UpdateZipEntry  tracker, app;
    Result          res = 0;

    FILE *zip = fopen(APP_ZIP_PATH, "rb");
    if (zip == NULL)
        return ERROR_ZIP(UPDATE_ZIP_READ);
    setvbuf(zip, NULL, _IOFBF, FILE_BUFFER);      // (read in big pieces, not a KB at a time)
    if (!UpdateZip_Find(zip, TRACKER_ENTRY, &tracker) || !UpdateZip_Find(zip, homebrew ? APP_3DSX_ENTRY : APP_CIA_ENTRY, &app))
        res = ERROR_NO_ENTRY;
    else if (homebrew && s_appPath[0] == '\0')
        res = ERROR_APP_PATH;

    bool newTracker = R_SUCCEEDED(res) && !UpdateZip_Same(TRACKER_PATH, &tracker);
    bool newApp = R_SUCCEEDED(res) && (!homebrew || !UpdateZip_Same(s_appPath, &app));
    if (newTracker)
    {
        mkdir("sdmc:/luma", 0777);
        mkdir("sdmc:/luma/sysmodules", 0777);
        res = ExtractBeside(zip, &tracker, TRACKER_PATH);
    }
    if (R_SUCCEEDED(res) && newApp && homebrew)
        res = ExtractBeside(zip, &app, s_appPath);

    if (R_SUCCEEDED(res) && newTracker)
    {
        res = Replace(TRACKER_PATH);
        s_trackerChanged = s_changed = R_SUCCEEDED(res);
    }
    if (R_SUCCEEDED(res) && newApp)
    {
        res = homebrew ? Replace(s_appPath) : InstallCia(zip, &app);
        s_changed = s_changed || R_SUCCEEDED(res);
    }
    // Then the store's files in the zip (newer ones also come from the repository like games'
    // files); a failure here isn't the update's: the next check fetches what's missing.
    if (R_SUCCEEDED(res))
    {
        int found, updated;
        Result store = ExtractStoreFiles(zip, &found, &updated);
        AppLog("store files: %d in the zip, %d written, result %08lX", found, updated, (unsigned long)(u32)store);
    }
    fclose(zip);

    if (R_FAILED(res))
    {
        char temporary[PATH_CAPACITY + 8];
        remove(TRACKER_PATH ".tmp");
        snprintf(temporary, sizeof(temporary), "%s.tmp", s_appPath);
        if (homebrew && s_appPath[0] != '\0')
            remove(temporary);
    }
    AppLog("app install: result %08lX, tracker %s, app %s (%s)", (unsigned long)(u32)res,
           newTracker ? (s_trackerChanged ? "replaced" : "not replaced") : "unchanged",
           newApp ? (R_SUCCEEDED(res) ? "replaced" : "not replaced") : "unchanged",
           homebrew ? s_appPath : "CIA");
    return res;
}

// Downloads release's zip to path and checks it against what GitHub says it is (its size and,
// if GitHub gives it, its SHA-256). *bytes, *status, hash (65 chars) and error say how it went.
static Result DownloadZip(const UpdateRelease *release, const char *path, u32 *bytes, u32 *status, char *hash, char *error)
{
    UpdateSha256 sha;

    hash[0] = '\0';
    *bytes = *status = 0;
    UpdateSha256_Start(&sha);
    FILE *file = fopen(path, "wb");
    if (file == NULL)
        return ERROR_WRITE;
    setvbuf(file, NULL, _IOFBF, FILE_BUFFER);
    Sink   sink = { 0, release->size, false, file, &sha, false, NULL };
    Result res = Http(release->url, &sink, ZIP_SECONDS, status, error);
    if (fclose(file) != 0 && R_SUCCEEDED(res))
        res = ERROR_WRITE;
    UpdateSha256_Finish(&sha, hash);
    *bytes = sink.used;
    if (R_SUCCEEDED(res) && (sink.used != release->size || (release->sha256[0] != '\0' && strcmp(hash, release->sha256) != 0)))
        res = ERROR_MISMATCH;
    return res;
}

// Downloads the release zip, checks it against what GitHub says it is, then installs it.
static Result InstallApp(void)
{
    char hash[65];
    u32  status, bytes;

    NetReset();
    Result res = DownloadZip(&s_release, APP_ZIP_PATH, &bytes, &status, hash, s_releaseError);
    NetLog("app download", 1);
    AppLog("app download %s: result %08lX, http %lu, %lu of %lu bytes, sha256 %s, GitHub's %s, error \"%s\"", s_release.version,
           (unsigned long)(u32)res, (unsigned long)status, (unsigned long)bytes, (unsigned long)s_release.size, hash,
           s_release.sha256[0] != '\0' ? s_release.sha256 : "not given", s_releaseError);

    if (R_SUCCEEDED(res))
    {
        s_installing = true;
        res = InstallFromZip();
    }
    remove(APP_ZIP_PATH);
    return res;
}

static void AppThread(void *arg)
{
    (void)arg;
    WifiBusy(true);
    s_appResult = InstallApp();
    WifiBusy(false);
    s_downloadFinished = true;
}

Result Update_InstallApp(void (*progress)(int done, int total), bool *trackerChanged, bool *changed)
{
    s32 priority = 0x30;

    *trackerChanged = *changed = false;
    if (!s_appNewer)
        return ERROR_NO_RELEASE;
    s_zipBytes = 0;
    s_installing = false;
    s_trackerChanged = s_changed = false;
    s_downloadFinished = false;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    s_thread = threadCreate(AppThread, NULL, STACK_SIZE, priority + 1, -2, false);
    if (s_thread == NULL)
        return ERROR_THREAD;

    // Drawn again at most every PROGRESS_MS (each call draws a frame, so it waits for the screen):
    // drawing every frame took the download's CPU time.
    const int total = (int)((s_release.size + 1023) / 1024);
    int       shownDone = -1, shownTotal = -1;
    u64       shownAt = 0;
    while (!s_downloadFinished)
    {
        const int all = s_installing ? 0 : total;
        const int done = s_installing ? 0 : (int)((s_zipBytes + 1023) / 1024);
        const u64 now = osGetTime();
        if (all != shownTotal || (done != shownDone && now - shownAt >= PROGRESS_MS))
        {
            shownDone = done, shownTotal = all, shownAt = now;
            progress(done, all);
        }
        else
            svcSleepThread(IDLE_NS);
    }

    threadJoin(s_thread, U64_MAX);
    threadFree(s_thread);
    s_thread = NULL;
    *trackerChanged = s_trackerChanged;
    *changed = s_changed;
    if (R_SUCCEEDED(s_appResult))
        s_appNewer = false;
    return s_appResult;
}

// ---- Starting the new version

// Luma's 3dsx loader, the "hb:ldr" port: the Homebrew Launcher opens a .3dsx by naming it here
// (command 2: its path on the SD card, without "sdmc:"; command 3: its argument list, a u32
// count then the strings) and closing. A .3dsx closing restarts the title it runs in (libctru
// chainloads to itself), and the loader then loads what was named, or boot.3dsx (the Homebrew
// Launcher) when nothing was: it forgets the name after each load.
#define HBLDR_PORT          "hb:ldr"
#define HBLDR_SET_TARGET    2
#define HBLDR_SET_ARGV      3
#define HBLDR_ARGV_SIZE     0x400
_Static_assert(4 + PATH_CAPACITY <= HBLDR_ARGV_SIZE, "the argument list holds the app's path");

static Result HbldrSend(Handle port, u32 command, const void *buffer, size_t size, int staticBuffer)
{
    u32 *cmdbuf = getThreadCommandBuffer();

    cmdbuf[0] = IPC_MakeHeader(command, 0, 2);
    cmdbuf[1] = IPC_Desc_StaticBuffer(size, staticBuffer);
    cmdbuf[2] = (u32)buffer;
    Result res = svcSendSyncRequest(port);
    return R_SUCCEEDED(res) ? (Result)cmdbuf[1] : res;
}

bool Update_CanRestart(void)
{
    Handle port;

    if (!envIsHomebrew())
        return true;
    if (s_appPath[0] == '\0' || R_FAILED(svcConnectToPort(&port, HBLDR_PORT)))
        return false;
    svcCloseHandle(port);
    return true;
}

bool Update_Restart(void)
{
    static u32 argv[HBLDR_ARGV_SIZE / 4];
    Handle     port;
    Result     res = ERROR_APP_PATH;

    if (!envIsHomebrew())
    {
        aptSetChainloaderToSelf();          // the title starts again: the new version, installed over it
        AppLog("app restart: CIA");
        return true;
    }

    if (s_appPath[0] != '\0' && R_SUCCEEDED(res = svcConnectToPort(&port, HBLDR_PORT)))
    {
        const char *target = s_appPath + 5;     // "sdmc:/3ds/..." -> "/3ds/..."
        memset(argv, 0, sizeof(argv));
        argv[0] = 1;                            // argv[0] is the whole path, as the Homebrew Launcher gives it
        strcpy((char *)&argv[1], s_appPath);
        res = HbldrSend(port, HBLDR_SET_TARGET, target, strlen(target) + 1, 0);
        if (R_SUCCEEDED(res))
            res = HbldrSend(port, HBLDR_SET_ARGV, argv, sizeof(argv), 1);
        svcCloseHandle(port);
    }
    AppLog("app restart: %s, result %08lX", s_appPath[0] != '\0' ? s_appPath : ".3dsx, path unknown",
           (unsigned long)(u32)res);
    return R_SUCCEEDED(res);
}

bool Update_NetworkReady(void)
{
    return s_socReady;
}

void Update_Stop(void)
{
    s_abort = true;
    bool stopped = s_thread == NULL || R_SUCCEEDED(threadJoin(s_thread, STOP_WAIT_NS));
    if (stopped)
    {
        SaveVersions();
        WifiBusy(false);
        if (s_curl != NULL)
            curl_easy_cleanup(s_curl);
        s_curl = NULL;
    }
    if (s_curlReady)
        curl_global_cleanup();
    if (s_sslReady)
        sslcExit();
    if (s_socReady)
        socExit();
    free(s_socBuffer);
}
