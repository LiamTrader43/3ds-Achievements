// An achievement done in parts, in a full view (the app's themes, the tracker's list): which of its
// parts show where. One column if they all fit in the lines there's room for, else two, left to
// right then down; when even two columns don't hold them all, the list scrolls by whole lines (L/R
// or a drag with the stylus). Plain C, shared by the app (ui.c) and the tracker (menu.c).
#ifndef PARTS_VIEW_H
#define PARTS_VIEW_H

typedef struct
{
    int columns;            // 1 or 2
    int rows;               // the lines shown
    int lines;              // the lines all the parts take: more than rows, and it scrolls
    int scroll;             // the first line shown, 0 .. lines - rows
    int first, count;       // the parts shown: first .. first + count - 1, in order
} PartsView;

// parts parts in rows lines of room, scrolled to line scroll (clamped here).
static inline void PartsView_Make(int parts, int rows, int scroll, PartsView *v)
{
    if (rows <= 0 || parts <= 0)
    {
        // No room (or nothing to show): nothing shows, and it doesn't scroll.
        v->columns = 1;
        v->rows = v->lines = v->scroll = v->first = v->count = 0;
        return;
    }
    v->rows = rows;
    v->columns = parts > v->rows ? 2 : 1;
    v->lines = parts > 0 ? (parts + v->columns - 1) / v->columns : 0;
    const int most = v->lines > v->rows ? v->lines - v->rows : 0;
    v->scroll = scroll < 0 ? 0 : scroll > most ? most : scroll;
    v->first = v->scroll * v->columns;
    const int end = (v->scroll + v->rows) * v->columns;
    v->count = (end < parts ? end : parts) - v->first;
}

#endif
