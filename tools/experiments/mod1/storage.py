"""Build disposable retained-draw storage variants from production process.c."""


MEASURE = """
size_t malvado_experiment_process_size(void) { return sizeof(Process); }
size_t malvado_experiment_process_capacity(MvContext *ctx)
{
    return mv_context_processes(ctx)->capacity;
}
"""


def project(source, variant):
    if variant == "baseline":
        return source + MEASURE + """
size_t malvado_experiment_draw_store_bytes(MvContext *ctx) { (void)ctx; return 0; }
"""
    eager = variant == "eager"
    if not eager and variant != "lazy":
        raise ValueError(variant)
    def replace_once(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise SystemExit(f"draw storage projection anchor drifted or duplicated: {old[:90]!r}")
        source = source.replace(old, new, 1)

    replace_once("typedef struct MessageNode {", """typedef struct {
    DrawNode *head, *tail;
    size_t count;
} DrawState;

typedef struct MessageNode {""")
    replace_once("    DrawNode *draw_head, *draw_tail;\n    size_t draw_count;\n",
                 "    DrawState *draw;\n" if eager else "")
    if not eager:
        replace_once("    size_t count, capacity;\n    MvProcessId next_id;",
                  "    size_t count, capacity;\n    struct DrawEntry *draws;\n    size_t draw_count, draw_capacity;\n    MvProcessId next_id;")
        replace_once("static _Atomic uint64_t next_runtime_id = 1;", """typedef struct DrawEntry {
    MvProcessId id;
    DrawState state;
} DrawEntry;

static size_t draw_index(const MvProcesses *p, MvProcessId id, int *found)
{
    size_t low = 0, high = p->draw_count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (p->draws[mid].id < id) low = mid + 1;
        else high = mid;
    }
    *found = low < p->draw_count && p->draws[low].id == id;
    return low;
}

static DrawState *draw_state(MvProcesses *p, MvProcessId id, int create)
{
    int found;
    size_t index = draw_index(p, id, &found);
    if (found) return &p->draws[index].state;
    if (!create) return NULL;
    if (p->draw_count == p->draw_capacity) {
        if (p->draw_capacity > SIZE_MAX / 2 / sizeof(*p->draws)) return NULL;
        size_t capacity = p->draw_capacity ? p->draw_capacity * 2 : 8;
        DrawEntry *entries = realloc(p->draws, capacity * sizeof(*entries));
        if (!entries) return NULL;
        p->draws = entries;
        p->draw_capacity = capacity;
    }
    memmove(&p->draws[index + 1], &p->draws[index],
            (p->draw_count - index) * sizeof(*p->draws));
    p->draws[index] = (DrawEntry){.id = id};
    ++p->draw_count;
    return &p->draws[index].state;
}

static DrawState draw_state_remove(MvProcesses *p, MvProcessId id)
{
    int found;
    size_t index = draw_index(p, id, &found);
    if (!found) return (DrawState){0};
    DrawState detached = p->draws[index].state;
    memmove(&p->draws[index], &p->draws[index + 1],
            (p->draw_count - index - 1) * sizeof(*p->draws));
    --p->draw_count;
    return detached;
}

static _Atomic uint64_t next_runtime_id = 1;""")

    if eager:
        replace_once("    if (!lineage) return MV_OUT_OF_MEMORY;", """    if (!lineage) return MV_OUT_OF_MEMORY;
    DrawState *draw = calloc(1, sizeof(*draw));
    if (!draw) { free(lineage); return MV_OUT_OF_MEMORY; }""")
        replace_once(".lineage = lineage, .priority", ".lineage = lineage, .draw = draw, .priority")

    old = """static void
release_draw_commands(Process *item)
{
    DrawNode *node = item->draw_head;
    item->draw_head = item->draw_tail = NULL;
    item->draw_count = 0;"""
    new = """static void
release_draw_state(DrawState *state)
{
    DrawNode *node = state->head;
    state->head = state->tail = NULL;
    state->count = 0;"""
    replace_once(old, new)
    read = "item->draw" if eager else "draw_state(mv_context_processes(ctx), item->id, 0)"
    replace_once("if (result == MV_OK) *out = item->draw_count;",
                 f"if (result == MV_OK) {{ DrawState *state = {read}; *out = state ? state->count : 0; }}")
    replace_once("if (result == MV_OK) release_draw_commands(item);",
                 "if (result == MV_OK) release_draw_state(item->draw);" if eager else """if (result == MV_OK) {
        DrawState detached = draw_state_remove(mv_context_processes(ctx), item->id);
        release_draw_state(&detached);
    }""")
    replace_once("    if (item->draw_count == SIZE_MAX) return MV_OVERFLOW;",
                 f"    DrawState *state = {read};\n    if (state && state->count == SIZE_MAX) return MV_OVERFLOW;")
    if not eager:
        replace_once("    if (item->draw_tail) item->draw_tail->next = node;", """    if (!state) state = draw_state(mv_context_processes(ctx), item->id, 1);
    if (!state) {
        free((void *)node->value.text);
        free(node);
        return MV_OUT_OF_MEMORY;
    }
    if (item->draw_tail) item->draw_tail->next = node;""")
    replace_once("    if (item->draw_tail) item->draw_tail->next = node;\n    else item->draw_head = node;\n    item->draw_tail = node;\n    ++item->draw_count;",
                 "    if (state->tail) state->tail->next = node;\n    else state->head = node;\n    state->tail = node;\n    ++state->count;")
    replace_once("    for (DrawNode *node = item->draw_head; node; node = node->next)",
                 f"    DrawState *state = {read};\n    for (DrawNode *node = state ? state->head : NULL; node; node = node->next)")
    release = ("release_draw_state(p->items[i].draw);\n        free(p->items[i].draw);" if eager
               else "DrawState detached_draw = draw_state_remove(p, DRAW_ID);\n        release_draw_state(&detached_draw);")
    for following, process_id in [("if (p->items[i].destroy)", "p->items[i].id"),
                                 ("p->cleanup_lineage = lineage;", "lineage->id")]:
        replace_once(f"release_draw_commands(&p->items[i]);\n        {following}",
                     release.replace("DRAW_ID", process_id) + f"\n        {following}")
    if not eager:
        replace_once("    free(p->items);", "    free(p->draws);\n    free(p->items);")
    size = "p->count * sizeof(DrawState)" if eager else "p->draw_capacity * sizeof(*p->draws)"
    return source + MEASURE + f"""
size_t malvado_experiment_draw_store_bytes(MvContext *ctx)
{{
    MvProcesses *p = mv_context_processes(ctx);
    return {size};
}}
"""
