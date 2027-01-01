// SPDX-License-Identifier: GPL-3.0-or-later
#include <infiltratr/intuition_v1.h>
#include <stddef.h>

typedef IfMenuLayoutV1 Layout;
typedef IfMenuStateV1 State;
typedef IfMenuRectV1 Rect;
typedef IfMenuPageV1 Page;
typedef IfMenuGroupV1 Group;
typedef IfMenuItemV1 Item;
typedef IfMenuCanvasV1 Canvas;

enum { CHANGED = IF_MENU_CONSUMED | IF_MENU_REPAINT };

static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }
static int clamp(int v, int low, int high) { return min(high, max(low, v)); }
static uint32_t fold(uint32_t k) { return k >= 'A' && k <= 'Z' ? k + ('a' - 'A') : k; }
static int hit(Rect r, int x, int y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

void OnMenu(Item *item) { if (item) item->flags &= ~IF_MENU_DISABLED; }
void OffMenu(Item *item) { if (item) item->flags |= IF_MENU_DISABLED; }
const Item *ItemAddress(const Layout *l, int32_t group, int32_t index)
{
    if (!l || !l->groups || group < 0 || group >= l->count || index < 0 ||
        !l->groups[group].items || index >= l->groups[group].count) return NULL;
    return &l->groups[group].items[index];
}

static int showPopup(State *,int32_t,int32_t,int32_t);
static uint32_t processInput(State *,const IfMenuEventV1 *,const char **);
static int paintStrip(const State *,const Canvas *,const IfMenuColoursV1 *);

int SetMenuStrip(State *s, uint32_t capacity, const Layout *l)
{
    if (!s || capacity < sizeof(*s) || !l || l->size < sizeof(*l) ||
        l->version != IF_MENU_ABI || !l->groups || l->count < 1 || l->count > IF_MENU_LIMIT ||
        l->titles < 0 || l->titles > l->count || l->width < 64 || l->width > 1048576 ||
        l->height < 34 || l->height > 1048576 || l->padding != 4 ||
        l->bar_height != (l->titles ? 28 : 0) || l->row_height != 26 || l->rule_height != 7 ||
        l->height < l->bar_height + l->row_height + 2 * l->padding) return 0;
    for (int i = 0; i < l->count; ++i) {
        const Group *g = &l->groups[i];
        const IfMenuMetricsV1 *m = &l->metrics[i];
        if (!g->items || g->count < 1 || g->count > IF_MENU_ITEM_LIMIT ||
            m->width < 64 || m->width > l->width || m->height < 1) return 0;
        if (i >= l->titles) continue;
        Rect t = m->title;
        if (!g->title || t.x < 0 || t.w < 1 || t.w > l->width ||
            t.x > l->width - t.w || t.y || t.h != l->bar_height) return 0;
    }
    *s = State{};
    s->size = sizeof(*s);
    s->version = IF_MENU_ABI;
    s->layout = l;
    s->popup = showPopup;
    s->input = processInput;
    s->paint = paintStrip;
    s->hover = -1;
    return 1;
}

static int valid(const State *s)
{
    if (!s || s->size < sizeof(*s) || s->version != IF_MENU_ABI || !s->layout ||
        s->depth < 0 || s->depth > IF_MENU_LIMIT) return 0;
    for (int i = 0; i < s->depth; ++i) {
        const Page *p = &s->pages[i];
        if (p->group < 0 || p->group >= s->layout->count) return 0;
        int count = s->layout->groups[p->group].count;
        if (p->first < 0 || p->first >= count || p->selected < -1 || p->selected >= count) return 0;
    }
    return 1;
}

static int enabled(const Item *item)
{
    return !(item->flags & (IF_MENU_SEPARATOR | IF_MENU_DISABLED));
}

static int row_height(const Layout *l, const Item *item)
{
    return item->flags & IF_MENU_SEPARATOR ? l->rule_height : l->row_height;
}

static Rect panel(const State *s)
{
    const Layout *l = s->layout;
    const IfMenuMetricsV1 *m = &l->metrics[s->pages[s->depth - 1].group];
    int top = s->pages[0].group < l->titles ? l->bar_height : 0;
    int h = min(l->height - top, m->height);
    return Rect{clamp(s->x, 0, l->width - m->width),
                  clamp(s->y, top, l->height - h), m->width, h};
}

static int showPopup(State *s, int32_t group, int32_t x, int32_t y)
{
    if (!valid(s) || group < 0 || group >= s->layout->count) return 0;
    s->depth = 1;
    s->hover = -1;
    s->pages[0] = Page{group, -1, 0};
    s->x = x;
    s->y = y;
    return 1;
}

static int next_item(const Group *g, int from, int direction)
{
    int i = from;
    if (i < 0 && direction < 0) i = 0;
    for (int n = 0; n < g->count; ++n) {
        i = (i + direction + g->count) % g->count;
        if (enabled(&g->items[i])) return i;
    }
    return -1;
}

static void reveal(State *s)
{
    Page *p = &s->pages[s->depth - 1];
    if (p->selected < 0) return;
    const Layout *l = s->layout;
    const Group *g = &l->groups[p->group];
    int available = panel(s).h - 2 * l->padding;
    int first = p->selected;
    for (int i = p->selected; i >= p->first; --i) {
        available -= row_height(l, &g->items[i]);
        if (available < 0) break;
        first = i;
    }
    p->first = first;
}

static void title(State *s, int group, int keyboard)
{
    const Layout *l = s->layout;
    showPopup(s, group, l->metrics[group].title.x, l->bar_height);
    if (keyboard) {
        s->pages[0].selected = next_item(&l->groups[group], -1, 1);
        reveal(s);
    }
}

static uint32_t activate(State *s, const Item *item, const char **command)
{
    if (!enabled(item)) return IF_MENU_CONSUMED;
    if (item->flags & IF_MENU_BRANCH) {
        if (!s->depth || s->depth >= IF_MENU_LIMIT || item->child < s->layout->titles ||
            item->child >= s->layout->count || item->child <= s->pages[s->depth - 1].group)
            return IF_MENU_CONSUMED;
        const Group *g = &s->layout->groups[item->child];
        s->pages[s->depth++] = Page{item->child, next_item(g, -1, 1), 0};
        reveal(s);
        return CHANGED;
    }
    if (!item->command) return IF_MENU_CONSUMED;
    *command = item->command;
    s->depth = 0;
    s->hover = -1;
    return CHANGED | IF_MENU_COMMAND;
}

static uint32_t keyboard(State *s, const IfMenuEventV1 *e, const char **command)
{
    const Layout *l = s->layout;
    uint32_t key = fold(e->key);
    if (!key) return s->depth ? IF_MENU_CONSUMED : IF_MENU_PASS;
    if (e->modifiers == IF_MENU_ALT) {
        for (int i = 0; i < l->titles; ++i) {
            if (fold(l->groups[i].mnemonic) == key) {
                title(s, i, 1);
                return CHANGED;
            }
        }
    }
    if (key == IF_MENU_F10 && !e->modifiers && l->titles) {
        if (s->depth) { s->depth = 0; s->hover = -1; }
        else title(s, 0, 1);
        return CHANGED;
    }
    if (s->depth && !e->modifiers) {
        Page *p = &s->pages[s->depth - 1];
        const Group *g = &l->groups[p->group];
        if (key == IF_MENU_ESCAPE || (key == IF_MENU_LEFT && s->depth > 1)) {
            --s->depth;
            s->hover = -1;
            return CHANGED;
        }
        if (key == IF_MENU_UP || key == IF_MENU_DOWN || key == IF_MENU_HOME || key == IF_MENU_END) {
            int direction = (key == IF_MENU_UP || key == IF_MENU_END) ? -1 : 1;
            int from = key == IF_MENU_HOME || key == IF_MENU_END ? -1 : p->selected;
            p->selected = next_item(g, from, direction);
            reveal(s);
            return CHANGED;
        }
        if (p->selected >= 0 && (key == IF_MENU_ENTER || key == ' ' ||
            (key == IF_MENU_RIGHT && (g->items[p->selected].flags & IF_MENU_BRANCH))))
            return activate(s, &g->items[p->selected], command);
        if (key == IF_MENU_LEFT || key == IF_MENU_RIGHT) {
            int root = s->pages[0].group;
            if (root >= l->titles) return IF_MENU_CONSUMED;
            int group = (root + l->titles + (key == IF_MENU_RIGHT ? 1 : -1)) % l->titles;
            title(s, group, 1);
            return CHANGED;
        }
        for (int i = 0; i < g->count; ++i) {
            if (enabled(&g->items[i]) && fold(g->items[i].mnemonic) == key) {
                p->selected = i;
                reveal(s);
                return activate(s, &g->items[i], command);
            }
        }
        return IF_MENU_CONSUMED;
    }
    /* Only shortcuts reachable through an enabled menu bar item are global. */
    unsigned char reachable[IF_MENU_LIMIT] = {0};
    for (int i = 0; i < l->count; ++i) {
        if (i >= l->titles && !reachable[i]) continue;
        const Group *g = &l->groups[i];
        for (int j = 0; j < g->count; ++j) {
            const Item *item = &g->items[j];
            if (!enabled(item)) continue;
            if (item->flags & IF_MENU_BRANCH) {
                if (item->child > i && item->child < l->count) reachable[item->child] = 1;
            } else if (item->modifiers == e->modifiers && fold(item->key) == key)
                return activate(s, item, command);
        }
    }
    return s->depth ? IF_MENU_CONSUMED : IF_MENU_PASS;
}

/* Painting and selection use the same row geometry, including separators. */
static int row_at(const State *s, int x, int y)
{
    const Layout *l = s->layout;
    Rect box = panel(s);
    const Page *p = &s->pages[s->depth - 1];
    const Group *g = &l->groups[p->group];
    int top = box.y + l->padding;
    if (x < box.x + l->padding || x >= box.x + box.w - l->padding || y < top) return -1;
    for (int i = p->first; i < g->count; ++i) {
        top += row_height(l, &g->items[i]);
        if (top > box.y + box.h - l->padding) break;
        if (y < top) return enabled(&g->items[i]) ? i : -1;
    }
    return -1;
}

static uint32_t processInput(State *s, const IfMenuEventV1 *e, const char **command)
{
    if (!command) return IF_MENU_PASS;
    *command = NULL;
    if (!valid(s) || !e) return IF_MENU_PASS;
    const Layout *l = s->layout;
    if (e->kind == IF_MENU_DISMISS) {
        int changed = s->depth || s->hover >= 0;
        s->hover = -1;
        s->depth = 0;
        return changed ? IF_MENU_REPAINT : IF_MENU_PASS;
    }
    if (e->kind == IF_MENU_KEY) return keyboard(s, e, command);
    if (e->kind == IF_MENU_WHEEL) {
        if (!s->depth) return IF_MENU_PASS;
        Rect box = panel(s);
        if (!hit(box, e->x, e->y)) return IF_MENU_CONSUMED;
        Page *p = &s->pages[s->depth - 1];
        const Group *g = &l->groups[p->group];
        int remaining = box.h - 2 * l->padding;
        int last = g->count;
        while (last && remaining >= row_height(l, &g->items[last - 1])) {
            --last;
            remaining -= row_height(l, &g->items[last]);
        }
        int first = clamp(p->first + clamp(e->steps, -g->count, g->count), 0, last);
        if (first == p->first) return IF_MENU_CONSUMED;
        p->first = first;
        p->selected = row_at(s, e->x, e->y);
        return CHANGED;
    }
    if (e->kind != IF_MENU_MOVE && e->kind != IF_MENU_PRESS) return IF_MENU_PASS;
    int click = e->kind == IF_MENU_PRESS;
    if (s->depth && hit(panel(s), e->x, e->y)) {
        Page *p = &s->pages[s->depth - 1];
        int row = row_at(s, e->x, e->y);
        int changed = p->selected != row;
        p->selected = row;
        if (click && row >= 0) return activate(s, ItemAddress(l, p->group, row), command);
        return changed ? uint32_t(CHANGED) : uint32_t(IF_MENU_CONSUMED);
    }
    int index = -1;
    for (int i = 0; i < l->titles; ++i) {
        if (hit(l->metrics[i].title, e->x, e->y)) { index = i; break; }
    }
    if (index >= 0 && (click || (s->depth && s->pages[0].group < l->titles))) {
        if (s->depth && index == s->pages[0].group) {
            if (!click) return IF_MENU_CONSUMED;
            s->depth = 0;
            s->hover = index;
        } else title(s, index, 0);
        return CHANGED;
    }
    if (s->depth) {
        if (!click) return IF_MENU_CONSUMED;
        s->depth = 0;
        s->hover = -1;
        return CHANGED;
    }
    uint32_t result = index >= 0 ? IF_MENU_CONSUMED : IF_MENU_PASS;
    if (s->hover != index) result |= IF_MENU_REPAINT;
    s->hover = index;
    return result;
}

static const IfMenuColoursV1 standard_colours = {
    0xff24272eu, 0xff30343eu, 0xff434954u, 0xfff2f5fau, 0xffabb6c6u,
    0xff808b9bu, 0xff58ccffu, 0xff164966u, 0xff101215u
};

static Rect inset(Rect rect, int d)
{
    return Rect{rect.x + d, rect.y + d, rect.w - 2*d, rect.h - 2*d};
}

static void fill(const Layout *l, const Canvas *c, Rect r, uint32_t colour, int radius)
{
    if (r.w <= 0 || r.h <= 0) return;
    radius = min(radius, min(r.w, r.h) / 2);
    int bottom = min(l->height, r.y + r.h);
    for (int y = max(0, r.y); y < bottom; ++y) {
        int edge = min(y - r.y, r.y + r.h - 1 - y);
        int skip = 0;
        if (edge < radius) {
            int dy = 2 * (radius - edge) - 1;
            for (; skip < radius; ++skip) {
                int dx = 2 * (radius - skip) - 1;
                if (dx*dx + dy*dy <= 4*radius*radius) break;
            }
        }
        int end = min(l->width, r.x + r.w - skip);
        uint32_t *line = c->pixels + (size_t)y * c->stride;
        for (int x = max(0, r.x + skip); x < end; ++x) line[x] = colour;
    }
}

static void tick(const Layout *l, const Canvas *c, Rect r, uint32_t colour)
{
    int y = r.y + r.h / 2;
    for (int i = 0; i < 12; ++i) {
        int offset = i < 4 ? i : 8 - i;
        fill(l, c, Rect{r.x + 6 + i, y + offset - 1, 2, 2}, colour, 0);
    }
}

static int paintStrip(const State *s, const Canvas *c, const IfMenuColoursV1 *colours)
{
    if (!valid(s) || !c || c->size < sizeof(*c) || !c->pixels || !c->text || !c->measure) return 0;
    const Layout *l = s->layout;
    if (c->stride < l->width || (uint64_t)c->stride * l->height > c->pixel_count ||
        (uint64_t)c->stride * l->height > SIZE_MAX / sizeof(uint32_t)) return 0;
    const IfMenuColoursV1 *p = colours ? colours : &standard_colours;
    fill(l, c, Rect{0, 0, l->width, l->bar_height}, p->panel, 0);
    for (int i = 0; i < l->titles; ++i) {
        Rect r = l->metrics[i].title;
        if (i == s->hover || (s->depth && s->pages[0].group == i))
            fill(l, c, inset(r, 2), p->raised, 5);
        c->text(c->context, r, l->groups[i].title, l->label_size, p->ink, IF_MENU_ALIGN_CENTRE);
    }
    if (!s->depth) return 1;
    const Page *page = &s->pages[s->depth - 1];
    const Group *g = &l->groups[page->group];
    Rect box = panel(s);
    fill(l, c, Rect{box.x + 2, box.y + 4, box.w, box.h}, p->shadow, 6);
    fill(l, c, box, p->border, 6);
    fill(l, c, inset(box, 1), p->panel, 5);
    Rect inner = inset(box, l->padding);
    int y = inner.y;
    int i = page->first;
    for (; i < g->count; ++i) {
        const Item *item = &g->items[i];
        int h = row_height(l, item);
        if (y + h > inner.y + inner.h) break;
        Rect row = {inner.x, y, inner.w, h};
        y += h;
        if (item->flags & IF_MENU_SEPARATOR) {
            fill(l, c, Rect{row.x + 8, row.y + h/2, row.w - 16, 1}, p->border, 0);
            continue;
        }
        int on = enabled(item);
        if (on && i == page->selected) fill(l, c, row, p->selected, 4);
        if (item->flags & IF_MENU_CHECKED) tick(l, c, row, on ? p->accent : p->muted);
        const char *key = item->flags & IF_MENU_BRANCH ? "›" : item->shortcut;
        int space = row.w - 32;
        int key_width = 0;
        if (key && *key) {
            int w = c->measure(c->context, key, l->shortcut_size);
            if (w > 0 && w <= space - 16) {
                key_width = w + 8;
                Rect clip = {row.x + row.w - 8 - w, row.y, w, h};
                c->text(c->context, clip, key, l->shortcut_size, on ? p->faint : p->muted, IF_MENU_ALIGN_END);
            }
        }
        Rect name = {row.x + 24, row.y, space - key_width, h};
        c->text(c->context, name, item->label, l->label_size, on ? p->ink : p->muted, IF_MENU_ALIGN_START);
    }
    if (page->first > 0)
        fill(l, c, Rect{box.x + box.w/2 - 6, box.y + 1, 12, 2}, p->faint, 1);
    if (i < g->count)
        fill(l, c, Rect{box.x + box.w/2 - 6, box.y + box.h - 3, 12, 2}, p->faint, 1);
    return 1;
}

