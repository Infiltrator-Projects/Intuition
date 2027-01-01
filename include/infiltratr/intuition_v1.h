#ifndef INFILTRATR_INTUITION_V1_H
#define INFILTRATR_INTUITION_V1_H

#include <infiltratr/menu_v1.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IF_INTUITION_PATH "/System/Libraries/intuition.so"

enum IfMenuEventKind {
    IF_MENU_MOVE, IF_MENU_PRESS, IF_MENU_KEY, IF_MENU_WHEEL, IF_MENU_DISMISS
};
enum IfMenuResult {
    IF_MENU_PASS = 0, IF_MENU_CONSUMED = 1, IF_MENU_REPAINT = 2, IF_MENU_COMMAND = 4
};
enum IfMenuAlignment {
    IF_MENU_ALIGN_START, IF_MENU_ALIGN_CENTRE, IF_MENU_ALIGN_END
};

typedef struct IfMenuEventV1 {
    uint32_t kind;
    int32_t x, y;
    int32_t steps; /* Positive scrolls down. */
    uint32_t key, modifiers;
} IfMenuEventV1;

typedef struct IfMenuPageV1 {
    int32_t group, selected, first;
} IfMenuPageV1;

/* One state per application window. Initialise or reset after layout changes. */
typedef struct IfMenuStateV1 {
    uint32_t size, version;
    const IfMenuLayoutV1 *layout;
    int32_t depth, hover, x, y;
    IfMenuPageV1 pages[IF_MENU_LIMIT];
} IfMenuStateV1;

/* Rounds, lines, fills and check marks are painted directly into the host's
   0xAARRGGBB buffer. The host supplies its text renderer for clipped glyphs. */
typedef struct IfMenuCanvasV1 {
    uint32_t size;
    uint32_t *pixels;
    uint64_t pixel_count;
    int32_t stride; /* In pixels. */
    void *context;
    void (*text)(void *context, IfMenuRectV1 clip, const char *utf8, int32_t size,
                 uint32_t colour, int32_t alignment);
    int32_t (*measure)(void *context, const char *utf8, int32_t size);
} IfMenuCanvasV1;

typedef struct IfMenuColoursV1 {
    uint32_t panel, raised, border, ink, faint, muted, accent, selected, shadow;
} IfMenuColoursV1;

int SetMenuStrip(IfMenuStateV1 *state, uint32_t capacity, const IfMenuLayoutV1 *layout);
void OnMenu(IfMenuItemV1 *item);
void OffMenu(IfMenuItemV1 *item);
const IfMenuItemV1 *ItemAddress(const IfMenuLayoutV1 *layout, int32_t group, int32_t index);

typedef struct IfIntuitionV1 {
    uint32_t size, version;
    int (*init)(IfMenuStateV1 *state, uint32_t capacity, const IfMenuLayoutV1 *layout);
    int (*popup)(IfMenuStateV1 *state, int32_t group, int32_t x, int32_t y);
    /* Returns a bit mask of IfMenuResult. On selection, command points
       into the application's menu definition. No application code is run. */
    uint32_t (*event)(IfMenuStateV1 *state, const IfMenuEventV1 *input, const char **command);
    /* A NULL palette selects the standard dark colours. */
    int (*paint)(const IfMenuStateV1 *state, const IfMenuCanvasV1 *canvas, const IfMenuColoursV1 *palette);
} IfIntuitionV1;

typedef const IfIntuitionV1 *(*IfGetIntuitionV1)(void);
const IfIntuitionV1 *infiltratr_intuition_v1(void);

#ifdef __cplusplus
}
#endif
#endif
