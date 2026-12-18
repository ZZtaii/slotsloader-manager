/*
 * sf6core_api.h -- SF6 Native UI Core: Public C ABI v1
 *
 * Pure C header (usable from C and C++). No C++ types, no exceptions
 * across this boundary.
 *
 * The SF6CoreAPI struct is APPEND-ONLY: future minor versions may add
 * new function pointers after the existing ones. Existing fields never
 * move, change type, or change semantics. Clients MUST NOT read past
 * struct_size bytes.
 *
 * String ownership: the core copies every string the client passes.
 * The client need not keep the string alive after the call returns.
 *
 * Threading: all callbacks are invoked on the game thread inside the
 * core's single LateUpdateBehavior callback, except the training pause-menu
 * callbacks (increment 8: the game's UI job threads, see SF6CorePmCallbacks). register_client and
 * unregister_client acquire an internal mutex and are safe to call
 * from a plugin's reframework_plugin_initialize. Callbacks never fire
 * before the core's own reframework_plugin_initialize has completed.
 *
 * Pre-init safety (design doc section 11.0): sf6core_get_api and
 * register_client are safe to call BEFORE the core's own
 * reframework_plugin_initialize runs. The function table is statically
 * allocated; registrations are queued and replayed when the core
 * initializes. Clients should call sf6core_get_api and register_client
 * in their own reframework_plugin_initialize (never in DllMain or
 * reframework_plugin_required_version).
 */

#ifndef SF6CORE_API_H
#define SF6CORE_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Version ---------------------------------------------------------- */

#define SF6CORE_ABI_VERSION  1

/* ---- Calling convention ----------------------------------------------- */

#define SF6CORE_CALL __cdecl

/* ---- Opaque handle ---------------------------------------------------- */

typedef struct SF6CoreClient SF6CoreClient;

/* ---- Enumerations ----------------------------------------------------- */

typedef enum SF6CoreStatus {
    SF6CORE_OK               = 0,
    SF6CORE_ERR_INVALID_ARG  = 1,
    SF6CORE_ERR_DUPLICATE_ID = 2,
    SF6CORE_ERR_DISABLED     = 3,
    SF6CORE_ERR_ABI_MISMATCH = 4,
    SF6CORE_ERR_NOT_FOUND    = 5,
    /* increment 3 (display API) */
    SF6CORE_ERR_WRONG_THREAD = 6,   /* element write requested off the game thread: refused */
    SF6CORE_ERR_FAULTED      = 7,   /* the engine call faulted (SEH or managed exception), or the
                                       element is quarantined after an earlier fault */
    SF6CORE_ERR_TYPE         = 8,   /* object is not of the expected type / not alive */
    SF6CORE_ERR_NOT_READY    = 9    /* resource not loaded yet, core not initialized yet */
} SF6CoreStatus;

typedef enum SF6CoreClientState {
    SF6CORE_CLIENT_ACTIVE              = 0,
    SF6CORE_CLIENT_DISABLED_BY_BREAKER = 1,
    SF6CORE_CLIENT_PENDING_INIT        = 2
} SF6CoreClientState;

typedef enum SF6CoreLogLevel {
    SF6CORE_LOG_ERROR = 0,
    SF6CORE_LOG_WARN  = 1,
    SF6CORE_LOG_INFO  = 2,
    SF6CORE_LOG_DEBUG = 3
} SF6CoreLogLevel;

/* ---- Callback signatures ---------------------------------------------- */

typedef void (SF6CORE_CALL *SF6CoreFlowCb)(
    int32_t old_id, int32_t new_id, void* user);

typedef void (SF6CORE_CALL *SF6CoreFrameCb)(
    uint64_t frame, void* user);

/* ---- Client descriptor ------------------------------------------------ */
/*
 * Passed to register_client. The core copies all strings.
 *
 * struct_size : sizeof(SF6CoreClientDesc).
 * client_id   : unique, non-NULL, max 63 chars. Duplicate = error.
 * client_version : informational, max 31 chars. May be NULL.
 * priority    : dispatch order (ascending). Ties broken by client_id
 *               byte-wise comparison (strcmp). Deterministic.
 */
typedef struct SF6CoreClientDesc {
    uint32_t    struct_size;
    const char* client_id;
    const char* client_version;
    int32_t     priority;
} SF6CoreClientDesc;

/* ---- Widget types (increment 2) ---------------------------------------- */

typedef struct SF6CoreWidget SF6CoreWidget;

typedef enum SF6CoreWidgetState {
    SF6CORE_WIDGET_PENDING  = 0,
    SF6CORE_WIDGET_LIVE     = 1,
    SF6CORE_WIDGET_FAILED   = 2
} SF6CoreWidgetState;

/*
 * Widget descriptor. Passed to create_widget.
 *
 * struct_size      : sizeof(SF6CoreWidgetDesc).
 * prefab_path      : UTF-8 path to the .pfb resource (copied by the core).
 * flow_ids         : array of flow IDs where the widget may be visible.
 *                    NULL or n_flow_ids == 0 means "visible in all flows".
 * n_flow_ids       : number of entries in flow_ids.
 * initial_x/y      : initial GUI position (EXPERIMENTAL â€” see docs).
 * initially_visible: 1 = visible (subject to flow context), 0 = hidden.
 */
typedef struct SF6CoreWidgetDesc {
    uint32_t       struct_size;
    const char*    prefab_path;
    const int32_t* flow_ids;
    uint32_t       n_flow_ids;
    float          initial_x;
    float          initial_y;
    int32_t        initially_visible;
} SF6CoreWidgetDesc;

/* ---- Lua bridge native-function types (increment 5, ADR-0002) ----------- */

typedef enum SF6CoreValType {
    SF6CORE_VAL_NIL    = 0,
    SF6CORE_VAL_BOOL   = 1,
    SF6CORE_VAL_INT    = 2,
    SF6CORE_VAL_DOUBLE = 3,
    SF6CORE_VAL_STRING = 4
} SF6CoreValType;

typedef struct SF6CoreValue {
    int32_t     type;       /* SF6CoreValType */
    int32_t     b;          /* boolean value (when type == BOOL) */
    int64_t     i;          /* integer value (when type == INT; managed addrs travel here) */
    double      d;          /* double  value (when type == DOUBLE) */
    const char* s;          /* string  value (when type == STRING); see ownership rules */
} SF6CoreValue;

/* Native function callable from Lua. Returns the number of values placed
 * in rets[0..max_rets-1], or < 0 on error (the bridge raises a Lua error
 * with a generic message). Runs on the calling Lua thread; the function
 * must NOT longjmp. Arg strings are valid only during the call. Returned
 * strings must stay valid until the function returns (the bridge copies
 * them into Lua before unwinding); a thread_local buffer is the expected
 * pattern. Max 16 args / 16 rets. */
typedef int32_t (SF6CORE_CALL *SF6CoreLuaFn)(
    void*              user,
    const SF6CoreValue* args,
    uint32_t           n_args,
    SF6CoreValue*      rets,
    uint32_t           max_rets);

/* ---- Display API types (increment 3, ADR-0011 Proposed) ----------------- */

/* Generic argument for obj_invoke. The core converts each value to the
 * method's real parameter type (int8..int64, uint*, float, double, bool,
 * enum, System.String from str, object/pointer from ptr). */
typedef enum SF6CoreArgType {
    SF6CORE_ARG_I64  = 0,
    SF6CORE_ARG_F64  = 1,
    SF6CORE_ARG_BOOL = 2,
    SF6CORE_ARG_PTR  = 3,
    SF6CORE_ARG_STR  = 4    /* UTF-8, converted to a managed System.String */
} SF6CoreArgType;

typedef struct SF6CoreArg {
    int32_t type;           /* SF6CoreArgType */
    int32_t reserved;
    union { int64_t i; double f; void* p; const char* s; } v;
} SF6CoreArg;

/* Row clone request (P4): the full "LL recipe" for adding a row to a
 * UIPartsList-style menu. Must be called from inside the game's own update
 * hook of that screen (e.g. a post-hook of <Flow>.Main.OnUpdate), never from
 * REFramework's UpdateBehavior: the engine hands back an unfinished object
 * there (see SF6_MenuRowsNative history). */
typedef struct SF6CoreRowCloneDesc {
    uint32_t    struct_size;
    void*       template_ctrl;    /* via.gui control of the row to duplicate (the template part's <Control>) */
    void*       parent_ctrl;      /* via.gui control the clone is attached to (template_ctrl.get_Parent()) */
    void*       template_part;    /* the template row's UIParts item: its get_Manager() creates the new part,
                                     its get_Layout() is copied, Manager.<OwnerParts>._Children receives it */
    const char* new_name;         /* GameObject/control name of the clone, e.g. "p_Spin_drvimpact" */
    float       pos_x, pos_y, pos_z; /* local position of the clone (via.vec3) */
    int32_t     visible;          /* initial set_Visible */
    int32_t     disabled;         /* initial set_IsDisable */
    const char* title_text;       /* UTF-8 text written to the clone's e_text_title, NULL = none */
} SF6CoreRowCloneDesc;

/* Per-client display statistics (diagnostics, TRC tests). */
typedef struct SF6CoreDisplayStats {
    uint32_t struct_size;
    uint64_t writes;              /* engine writes performed */
    uint64_t skipped_identical;   /* writes skipped because the value was unchanged */
    uint64_t refused;             /* refused: wrong type, dead object, wrong thread, disabled */
    uint64_t faults;              /* engine calls that faulted (SEH or managed exception) */
    uint64_t quarantined;         /* calls refused because the element faulted before */
} SF6CoreDisplayStats;

/* What a via.gui.Texture shows (ui_get_texture_state, increment 10, ADR-0020). struct_size: set by the caller; a later
 * core fills only the fields the caller's size covers. */
typedef struct SF6CoreTextureState {
    uint32_t struct_size;
    int32_t  asset_type;          /* via.gui.TextureAssetType: 0 UV sequence, 1 texture */
    void*    texture_holder;      /* getTexture(): one reference owned by the caller (release it), NULL = none;
                                     accepted back by ui_set_texture_rect */
    void*    uv_sequence;         /* get_UVSequence(): identity only, no reference (compare it, never use it later) */
    uint32_t uv_sequence_no;
    uint32_t uv_pattern_no;
    int32_t  uv_type;             /* via.gui.UVValueType: 0 Rect (pixels), 1 UV (ratio), 2 Legacy */
    float    u, v, w, h;          /* get_UVU / UVV / UVW / UVH */
    float    size_w, size_h;      /* get_Size */
    uint32_t color;               /* get_Color: raw via.Color rgba, as ui_set_color takes it */
} SF6CoreTextureState;

/* ---- Option dialog types (increment 6, ADR-0013) ---------------------- */

/* The game's own option window (app.Option units shown by
 * UIFlowOptionBGDialog) filled with the clients' groups and entries. One
 * engine for every client: the core builds the tree from all the groups,
 * drives the dialogs once per frame (before the clients' frame callbacks)
 * and routes each entry's events to the client that created it. Group and
 * entry ids are the core's (>= 0), unique across clients. */
typedef enum SF6CoreOptKind {
    SF6CORE_OPT_BUTTON = 0,
    SF6CORE_OPT_SLIDER = 1,
    SF6CORE_OPT_CHOICE = 2
} SF6CoreOptKind;

typedef struct SF6CoreOptEntryDesc {
    uint32_t           struct_size;
    int32_t            kind;          /* SF6CoreOptKind */
    const char*        key;           /* the entry's key (NULL = "") */
    const char*        title;
    const char*        desc;
    const char* const* options;       /* choice: the labels */
    uint32_t           n_options;
    int64_t            min_val;       /* slider range */
    int64_t            max_val;
    int64_t            value;         /* choice: 1-based; slider: raw; button: unused */
    /* core 0.9.10 (increment 14, appended: read only when struct_size covers them): the value the game's "Restore Default
       Settings" gives the row in a section with rows (opt_section_place_rows). has_default 0: choice 1, slider min_val. */
    int32_t            has_default;
    int64_t            default_value; /* choice: 1-based; slider: raw */
} SF6CoreOptEntryDesc;

/* What a button press asks for, filled by the owner's on_button. */
typedef struct SF6CoreOptButtonResult {
    int32_t kind;                     /* 0 nothing, 1 close the window, 2 open the page `key` */
    int32_t rebuild;                  /* kind 2: rebuild the tree first */
    int32_t push;                     /* kind 2: the page goes on top of the current one */
    int32_t pop;                      /* kind 2: back to the parent page */
    char    key[128];
} SF6CoreOptButtonResult;

/* Per-client callbacks, called on the game thread from the core's frame
 * (or its BeginRendering pump), guarded like frame callbacks. A callback
 * may call the opt_* functions (re-entrant: nothing is locked meanwhile).
 * Any member may be NULL. */
typedef struct SF6CoreOptCallbacks {
    uint32_t struct_size;
    void*    user;
    /* one of the client's entries changed in the game (choice 1-based, slider raw) */
    void (SF6CORE_CALL *on_value)(void* user, int64_t entry, int64_t value);
    /* one of the client's buttons was pressed; out is zeroed before the call */
    void (SF6CORE_CALL *on_button)(void* user, int64_t entry, SF6CoreOptButtonResult* out);
    /* every client: a dialog was created / a page was set up (rows = how many
     * of this client's entries it shows) / the top page was closed by the
     * game / the window closed */
    void (SF6CORE_CALL *on_dialog_created)(void* user, void* param);
    void (SF6CORE_CALL *on_page_setup)(void* user, void* param, uint32_t rows);
    void (SF6CORE_CALL *on_page_popped)(void* user, void* param);
    void (SF6CORE_CALL *on_window_closed)(void* user);
} SF6CoreOptCallbacks;

/* opt_navigate flags */
#define SF6CORE_OPT_NAV_REBUILD 1
#define SF6CORE_OPT_NAV_NOW     2
#define SF6CORE_OPT_NAV_PUSH    4
#define SF6CORE_OPT_NAV_POP     8

/* A client's section in the left list of a game Options tab (opt_section_state, increment 13). struct_size: set by
 * the caller; a later core fills only the fields the caller's size covers. Read once per core frame, before the
 * clients' frame callbacks: the values are this frame's. */
typedef struct SF6CoreOptSectionState {
    uint32_t struct_size;
    int32_t  shown;           /* the Options screen is up on the section's tab and its left list holds the section */
    int32_t  focused;         /* shown, the screen's MAIN state on its left list, and its cursor on the section */
    int32_t  held;            /* the client's hold is on (opt_section_hold) */
    uint32_t decides;         /* Confirm presses the game made on the section since it was placed (a count: compare
                                 it with the last one seen); stays 0 when the decide hook is not installed */
    int32_t  menu_state;      /* app.UIOptionSettingMenu.eMenuState (0 MAIN, 1 SUB...), -1 when the screen is not up */
    int32_t  list_state;      /* app.UIOptionSettingMenu.eListState (0 MainList, 1 SubList...), -1 when not up */
    int32_t  tab;             /* app.Option.TabType shown, -1 when not up */
    void*    agent;           /* the screen's app.UIAgent (GameObject "OptionSettingMenu"), NULL when not up */
    void*    control_main;    /* its ControlMain (c_main), NULL when not up */
    void*    right_panel;     /* the right side's panel (OptionMenuParam.mCtrlBGRight, c_bg_right), NULL when not up */
    void*    item;            /* the left list's control that shows the section (its p_OptionUnit_N_switch_show), NULL
                                 unless shown */
    float    area[4];         /* the right side (c_bg_right/e_bg): x, y (its top left), w, h in screen units; 0 when
                                 not up */
    /* core 0.9.10 (increment 14, appended): a section with rows (opt_section_place_rows): the entry whose row is under
       the cursor of the right list (the game's sub list), 0 when the cursor is on the left list, on another section's
       rows, or the screen is not up. Always 0 for a section with a client page. */
    int64_t  focused_entry;
    /* core 0.9.10 (increment 14, appended): a section with a client page (opt_section_place): the game's "Restore Default
       Settings" confirmed with the left list's cursor on it (a count: compare it with the last one seen; the game has no
       unit of it to reset, the client puts its page's settings back). Always 0 for a section with rows (the game resets
       those itself) and when the hook is not installed. */
    uint32_t resets;
} SF6CoreOptSectionState;

/* ---- Training pause-menu types (increment 8, ADR-0016) ---------------- */

/* The game's training pause menu (app.training.UIFlowTrainingMenu) filled
 * with the clients' pages and rows. One engine for every client: the core
 * builds the menu data (rows of FuncType 345 with the clients' texts), puts
 * each page into the sub-page strip of a primary tab, answers the game for
 * its own rows only (the game's rows and unknown rows pass through), renders
 * the spins and merges the clients' key-guide hints. Page and row ids are the
 * core's (>= 0), unique across clients and kinds. See docs/PAUSE_MENU.md. */
typedef enum SF6CorePmKind {
    SF6CORE_PM_BUTTON = 0,
    SF6CORE_PM_SPIN   = 1
} SF6CorePmKind;

typedef struct SF6CorePmPageDesc {
    uint32_t    struct_size;
    int32_t     primary_func;   /* TrainingFuncType of the primary tab whose sub-page strip receives the page */
    int32_t     strip_index;    /* position in that strip, 0 = first */
    const char* title;          /* strip label */
    const char* guide;          /* page guide line */
} SF6CorePmPageDesc;

typedef struct SF6CorePmRowDesc {
    uint32_t    struct_size;
    int32_t     kind;           /* SF6CorePmKind */
    const char* title;
    const char* guide;
    uint32_t    capacity;       /* spin: option slots built once (1..64) */
    int32_t     keep_open;      /* button: 1 = the menu stays open after the decide */
    float       arrow_spread;   /* spin: extra distance between the arrows, 0 = the game's layout */
} SF6CorePmRowDesc;

/* Core 0.9.38 (pm_game_row): a spin row of the client at the end of one of the
 * GAME's pages of the menu. page_func is the page's own TrainingFuncType: a
 * primary tab without sub-pages (7 = Screen Display Settings) or a page of a
 * strip (107 Record, 108 Replay, 134 / 135 / 136 the reversal pages). */
typedef struct SF6CorePmGameRowDesc {
    uint32_t    struct_size;
    int32_t     page_func;      /* the game page's _FuncType (not a primary tab with sub-pages, not 345) */
    int32_t     kind;           /* SF6CORE_PM_SPIN (the only kind taken) */
    const char* title;
    const char* guide;
    uint32_t    capacity;       /* option slots built once (1..64) */
    float       arrow_spread;   /* extra distance between the arrows, 0 = the game's layout */
    /* read only when struct_size covers them; a shorter pre-release struct
     * gets SF6CORE_PM_PLACE_END */
    int32_t     place;          /* SF6CorePmPlace */
    int32_t     index;          /* SF6CORE_PM_PLACE_BEFORE: before the game's row `index` of the page (0-based
                                 * among the game's own rows, ours not counted; past the last = the end) */
} SF6CorePmGameRowDesc;

/* Where pm_game_row puts the row among the game's rows of the page. Rows
 * of ours at the same place keep their creation order. */
typedef enum SF6CorePmPlace {
    SF6CORE_PM_PLACE_END         = 0,   /* after the page's last row */
    SF6CORE_PM_PLACE_AFTER_SPINS = 1,   /* right after the page's last spin row (before the separator / buttons
                                         * that follow; a page without spins: the end) */
    SF6CORE_PM_PLACE_BEFORE      = 2    /* before the game's row `index` */
} SF6CorePmPlace;

typedef struct SF6CorePmHint {
    int32_t     button;         /* the game's digital config id (decide 90, cancel 91, X 92, Y 93, LB 94, RB 95, LT 96, RT 97) */
    const char* text;           /* copied by the core before the callback returns to the game */
} SF6CorePmHint;

/* Per-client callbacks. They run SYNCHRONOUSLY on the game's UI job threads,
 * inside the menu's own update (several threads, concurrently: the client
 * must be thread-safe), SEH-guarded and counted on the client's breaker.
 * They may call any pm_* function; they must never call the menu's own
 * update methods back (ViewUpdate, UpdateSpinBox...: R4). Any member may be
 * NULL. */
typedef struct SF6CorePmCallbacks {
    uint32_t struct_size;
    void*    user;
    /* a button of the client was pressed (decide) */
    void     (SF6CORE_CALL *on_decide)(void* user, int64_t row);
    /* a spin's current option, 0-based (NULL: the core keeps the value itself) */
    int32_t  (SF6CORE_CALL *spin_value)(void* user, int64_t row);
    /* the player moved a spin to option `index` (0-based) */
    void     (SF6CORE_CALL *on_spin)(void* user, int64_t row, int32_t index);
    /* one of the client's pages was built (shown 1), or another page of its
     * strip was built / the menu closed / the page was removed (shown 0) */
    void     (SF6CORE_CALL *on_page_shown)(void* user, int64_t page, int32_t shown);
    /* hints for the focused row (any row, the game's included: its
     * app.training.TrainingMenuData); returns how many of out[0..max-1] it filled */
    uint32_t (SF6CORE_CALL *hints)(void* user, void* focused_menu_data, SF6CorePmHint* out, uint32_t max);
    /* Core 0.9.5 (appended: an older core copies the struct up to its own
     * size and never calls it). Confirm on a spin row: the decide input
     * (keyboard F, a pad's south button A / Cross) went down while one of the
     * client's spin rows had the focus on its shown page, the same row focused
     * on the frame before. The game gives a spin row no decide of its own, so
     * the core reads that input raw, only while a client sets this member.
     * Runs on the GAME THREAD, from the core's frame (before the clients' frame
     * callbacks), unlike the callbacks above. Press edge only: a held key never
     * sends it again. The core does not know the client's own dialogs: the
     * client ignores it while one of them is over the menu. NULL = none. */
    void     (SF6CORE_CALL *on_confirm)(void* user, int64_t row);
    /* Core 0.9.43 (increment 18, appended: an older core never calls them; read get_version). All three run on the
     * GAME THREAD, from the core's frame, with no lock of the engine held. NULL = none.
     * on_x: the game's X (pad X / Square; keyboard R on the default layout) was pressed on one of the client's rows (a
     * row of a client page or of a game page): TrainingMenuFunc.OptionXFunction carried that row. The game does nothing
     * with X on a client row; the key-guide hint for it is the client's (hints, button 92). */
    void     (SF6CORE_CALL *on_x)(void* user, int64_t row);
    /* on_child: one of the client's child rows (pm_child_row) in the game's in-place list: event SF6CORE_PM_CHILD_*;
     * value: the number of a NUMBER row (CHANGED), 0 otherwise. For OPENED / CLOSED, child is the parent row. */
    void     (SF6CORE_CALL *on_child)(void* user, int64_t child, int32_t event, int32_t value);
    /* on_pick: a borrow of the game's reversal move picker (pm_pick_open) ended; the game's reversal data is as it was
     * before the borrow (pick->restored says how many values had to be written back). */
    void     (SF6CORE_CALL *on_pick)(void* user, int64_t ticket, const struct SF6CorePmPick* pick);
    /* Core 0.9.46 (appended): one of the client's Training shortcuts (pm_shortcut) was pressed (SF6CORE_SHORTCUT_TRIGGER) or let go
     * (SF6CORE_SHORTCUT_RELEASE), as the game's Shortcut Settings binds it. GAME THREAD, from the core's frame. NULL = none. */
    void     (SF6CORE_CALL *on_shortcut)(void* user, int64_t shortcut, int32_t event);
} SF6CorePmCallbacks;

typedef enum SF6CoreShortcutEvent {
    SF6CORE_SHORTCUT_TRIGGER = 1,   /* the binding went down (the game's onShortcutTrigger) */
    SF6CORE_SHORTCUT_RELEASE = 2    /* it went up (onShortcutRelease) */
} SF6CoreShortcutEvent;

/* A Training shortcut of the client (pm_shortcut, core 0.9.46). */
typedef struct SF6CoreShortcutDesc {
    uint32_t    struct_size;
    const char* key;            /* stable id of the binding in reframework/data/sf6core/shortcuts.json ("training_lab.place") */
    const char* title;          /* the row's name in the game's Shortcut Settings */
    const char* guide;          /* the guide line of that row */
} SF6CoreShortcutDesc;

/* ---- Increment 18 (core 0.9.43): child rows in the game's in-place list, X on a row, the move picker borrowed ----
 *
 * The game's in-place list (app.training.UIFlowTrainingMenu_SpinList, TrainingManager.MenuType.SPINLIST) is what Y opens
 * under Dummy Settings > Drive Reversal = Random: its rows are the _ChildData of the focused spin row's current option,
 * drawn in place under that row. A client gives one of its spin rows (pm_row / pm_game_row) child rows; the core makes
 * every option of that row such an option (ItemType SPIN_ITEM_GUIDE, the X icon beside the value) and opens / closes
 * the list on the client's word (pm_child_open, typically from on_x). See docs/PAUSE_MENU.md, "Child rows". */
typedef enum SF6CorePmChildKind {
    SF6CORE_PM_CHILD_NUMBER = 0,   /* a numeric spin: min..max by step, the unit text after the number (the game's way) */
    SF6CORE_PM_CHILD_VALUE  = 1,   /* a value shown as text (a client text or a game message GUID); Confirm reaches the client */
    SF6CORE_PM_CHILD_SLOT   = 2,   /* core 0.9.49, the framed window (core 0.9.51: and a section page, pm_tab): the game's slot row
                                      of Reversal Settings (ItemType REVERSAL_ITEM): its On / Off switch, the title ("Slot 1"), a centre
                                      text, a right and an east text (pm_child_slot); Y on it sends on_child Y, Confirm as a VALUE row
                                      (CONFIRMED, pm_child_pick), X as any child (pm_child_x). Spread over the window's full row width.
                                      Core 0.9.52: on a section page, X on a slot with rows of its own opens them in the game's in-place
                                      list (as X on a Reversal Settings slot: its Delay / Count Settings), not in a window. */
    SF6CORE_PM_CHILD_BUTTON = 3    /* core 0.9.52, a section page only (pm_tab): the game's button row (ItemType TEXT_ONLY, as Recording
                                      Settings > Replay's "Start Replay"); Confirm on it sends on_child CONFIRMED and closes the pause menu,
                                      as the game's own button does. desc.confirm: the guide bar's word for Confirm.
                                      Core 0.9.61: a section button with rows of its own (pm_child_row with the button as the parent:
                                      NUMBER, VALUE or BUTTON rows) opens them in the game's framed window, titled with the button's
                                      name, instead of closing the menu (on_child CONFIRMED, then OPENED / CLOSED with the button as the
                                      parent); Back closes it. A BUTTON row there: Confirm sends CONFIRMED and closes what
                                      pm_child_closes says (the window by default). */
} SF6CorePmChildKind;

typedef enum SF6CorePmChildEvent {
    SF6CORE_PM_CHILD_CHANGED   = 1,   /* a NUMBER row's value moved (value = the new number) */
    SF6CORE_PM_CHILD_CONFIRMED = 2,   /* Confirm (keyboard F, pad A / Cross) on a VALUE row of the open list */
    SF6CORE_PM_CHILD_OPENED    = 3,   /* the list of the row's children opened (child = the parent row) */
    SF6CORE_PM_CHILD_CLOSED    = 4,   /* it closed (child = the parent row) */
    SF6CORE_PM_CHILD_X         = 5,   /* core 0.9.45: X (pad X / Square, keyboard R) on a child of the framed window that has an
                                         X word (pm_child_x) */
    SF6CORE_PM_CHILD_Y         = 6,   /* core 0.9.49: Y (pad Y / Triangle, keyboard T) on a SLOT child of the framed window (its switch:
                                         the client answers with pm_child_slot) */
    SF6CORE_PM_CHILD_STEP      = 7    /* core 0.9.79: left (value -1) or right (+1) on a VALUE child of the framed window shown between
                                         the game's arrows (pm_child_arrows): the client answers with pm_child_set (its new text) */
} SF6CorePmChildEvent;

/* Core 0.9.61 (pm_child_closes): what Confirm on a BUTTON row of a section button's window closes */
typedef enum SF6CorePmClose {
    SF6CORE_PM_CLOSE_NONE   = 0,   /* nothing: on_child CONFIRMED only, the window stays */
    SF6CORE_PM_CLOSE_WINDOW = 1,   /* the window, as its Back (the default): the section's page again */
    SF6CORE_PM_CLOSE_MENU   = 2    /* the window and the pause menu, as Back then Start: the game runs again */
} SF6CorePmClose;

typedef struct SF6CorePmChildDesc {
    uint32_t    struct_size;
    int32_t     kind;           /* SF6CorePmChildKind */
    const char* title;
    const char* guide;          /* the game's guide line while the row has the focus */
    int32_t     min, max, step; /* NUMBER: the range and the step (step >= 1) */
    const char* unit;           /* NUMBER: the unit shown after the number ("cm"), NULL = none */
    const char* confirm;        /* VALUE: the guide bar's word for Confirm on the row ("Choose"), NULL = none. A VALUE row
                                   shows no arrows and left / right do nothing on it: Confirm is its only input (core 0.9.79:
                                   unless pm_child_arrows gives it the game's arrows in the framed window) */
} SF6CorePmChildDesc;

/* Core 0.9.51 (pm_tab): a primary section of the client in the game's training pause menu, a tab of the top strip (as Basic
 * Settings or Reversal Settings) placed right after the game's tab whose own _FuncType is after_func (TrainingFuncType: 5 =
 * Reversal Settings; a list without that tab: where it would stand). Its rows are child rows (pm_child_row with the section as
 * the parent): see pm_tab. */
typedef struct SF6CorePmTabDesc {
    uint32_t    struct_size;
    int32_t     after_func;     /* the game tab it follows, by its _FuncType (1..8 read in game, 28/11) */
    const char* title;          /* the tab's name in the strip */
    const char* guide;          /* the tab's guide line */
} SF6CorePmTabDesc;

typedef enum SF6CorePmPickResult {
    SF6CORE_PM_PICK_PICKED    = 0,  /* an entry was decided: fighter_id / type / skill / level say which */
    SF6CORE_PM_PICK_CANCELLED = 1,  /* the picker was left without a pick */
    SF6CORE_PM_PICK_FAILED    = 2   /* it could not be opened, or did not come up (logged) */
} SF6CorePmPickResult;

typedef struct SF6CorePmPick {
    uint32_t struct_size;
    int32_t  result;            /* SF6CorePmPickResult */
    int32_t  fighter_id;        /* the fighter whose lists the picker showed, -1 unknown */
    int32_t  type;              /* app.training.ReversalType of the entry: its tab (0 Normal Moves, 1 Unique Attacks,
                                   2 Special Moves, 3 Super Arts, 4 Record, 5 Common Actions) */
    int32_t  skill;             /* the entry's place in its tab (SetReversalData's skillIndex) */
    int32_t  level;             /* its strength (Special Moves), 0 otherwise */
    int32_t  restored;          /* values of the game's reversal rows written back after the borrow (0: nothing moved) */
} SF6CorePmPick;

/* name_scroll (core 0.9.78): its flags, and what it answers (what the core holds on the text now) */
#define SF6CORE_SCROLL_RELEASE    1u   /* flag: put the text back as found at once (the client gives it back while it lives on) */
#define SF6CORE_SCROLL_NONE       0    /* as the game has it: a text that fits, or not looked at yet */
#define SF6CORE_SCROLL_MEASURING  1    /* measured (two frames): its fit off, its region the core's */
#define SF6CORE_SCROLL_FULL       2    /* fits its place, not its region: at full size, its AutoRegionFit off */
#define SF6CORE_SCROLL_SLIDING    3    /* slides: its Position, ScissorRect, ControlPoint, PageAlignment and fit are the core's */

/*
 * Check whether a function pointer is readable in the API struct.
 * Usage: if (SF6CORE_HAS(api, create_widget)) { api->create_widget(...); }
 */
#define SF6CORE_HAS(api, member) \
    ((api)->struct_size >= \
     (uint32_t)( (size_t)(&((const SF6CoreAPI*)0)->member) + sizeof((api)->member) ))

/* ---- Function pointer type for GetProcAddress loading ----------------- */

typedef const struct SF6CoreAPI* (SF6CORE_CALL *SF6CoreGetApiFn)(
    uint32_t abi_version);

/* ---- API function table ----------------------------------------------- */

typedef struct SF6CoreAPI {
    uint32_t abi_version;
    uint32_t struct_size;

    /* Core version string (static, e.g. "0.1.0"). */
    const char* (SF6CORE_CALL *get_version)(void);

    /* Register a client. Writes handle to *out on success.
     * Safe to call before core init (queued; state = PENDING_INIT). */
    SF6CoreStatus (SF6CORE_CALL *register_client)(
        const SF6CoreClientDesc* desc,
        SF6CoreClient**          out);

    /* Unregister a client. Handle is invalid after this call.
     * Must NOT be called from inside a callback. */
    void (SF6CORE_CALL *unregister_client)(SF6CoreClient* client);

    /* Set the flow-change callback. NULL cb clears it. */
    SF6CoreStatus (SF6CORE_CALL *set_flow_callback)(
        SF6CoreClient* client,
        SF6CoreFlowCb  cb,
        void*          user);

    /* Set the per-frame callback. NULL cb clears it. */
    SF6CoreStatus (SF6CORE_CALL *set_frame_callback)(
        SF6CoreClient* client,
        SF6CoreFrameCb cb,
        void*          user);

    /* Current flow ID from _FlowMap._ID. Returns -1 if unknown. */
    int32_t (SF6CORE_CALL *get_flow_id)(void);

    /* Log through the core (file + REFramework log). */
    void (SF6CORE_CALL *log)(
        SF6CoreClient*  client,
        SF6CoreLogLevel level,
        const char*     msg);

    /* Query the client's current state. */
    SF6CoreClientState (SF6CORE_CALL *get_client_state)(
        SF6CoreClient* client);

    /* -- Increment 2: Widgets (Tier 3, ADR-0003) -------------------------- */

    /* Create a widget from a prefab. The widget is queued and instantiated
     * on the game thread in the commit phase. Returns a handle immediately
     * (state = PENDING). Returns ERR_INVALID_ARG if desc or out is NULL,
     * or if prefab_path is empty. */
    SF6CoreStatus (SF6CORE_CALL *create_widget)(
        SF6CoreClient*            client,
        const SF6CoreWidgetDesc*  desc,
        SF6CoreWidget**           out);

    /* Query a widget's current state (PENDING / LIVE / FAILED). */
    SF6CoreWidgetState (SF6CORE_CALL *get_widget_state)(
        SF6CoreWidget* widget);

    /* Set text on a widget element found by name path (slash-separated,
     * e.g. "c_main/item1/e_text_left"). Compare-before-write (R7).
     * Queued, applied in the commit phase. */
    SF6CoreStatus (SF6CORE_CALL *widget_set_text)(
        SF6CoreWidget* widget,
        const char*    element_path,
        const char*    utf8_text);

    /* Set client-requested visibility. Effective visibility =
     * client flag AND (flow_ids empty OR current_flow in flow_ids).
     * Re-evaluated on every flow change. Uses agent state Show/Hide. */
    SF6CoreStatus (SF6CORE_CALL *widget_set_visible)(
        SF6CoreWidget* widget,
        int32_t        visible);

    /* Set widget position (EXPERIMENTAL). Uses get_Position/set_Position
     * on the root via.gui control (via.vec3: x, y, z=0). */
    SF6CoreStatus (SF6CORE_CALL *widget_set_position)(
        SF6CoreWidget* widget,
        float          x,
        float          y);

    /* Queue widget destruction. Releases the managed object reference
     * and calls via.GameObject.destroy. Never calls remove(). */
    SF6CoreStatus (SF6CORE_CALL *destroy_widget)(
        SF6CoreWidget* widget);

    /* -- Increment 2: Element visibility (for ZenMode port) --------------- */

    /* Declare desired visibility for a game-owned GUI element.
     * gui_owner_name: the GUI agent's GameObject name (e.g.
     *   "BattleHud_AccountInfo"). element_path: slash-separated
     *   name path from the View root (e.g. "c_main/c_hud/c_RankInfo").
     *   Supports glob wildcards: '*' matches zero or more characters
     *   within a segment (e.g. "p_BattleHudAccountInfo_*").
     *   A segment of just '*' matches any child name.
     * hidden: 1 = hide (set_ForceInvisible true), 0 = restore original
     *   visibility. Enforced at draw time via on_pre_gui_draw_element
     *   (O(1) owner lookup, no per-frame tree scan when no hides); that
     *   callback needs REFramework plugin API >= 1.14: below, hiding is off.
     *   Re-resolved on flow changes. Restored when client unregisters
     *   or is breaker-disabled. */
    SF6CoreStatus (SF6CORE_CALL *set_element_hidden)(
        SF6CoreClient* client,
        const char*    gui_owner_name,
        const char*    element_path,
        int32_t        hidden);

    /* -- Increment 3: Display API (ADR-0011, Proposed) ---------------------
     *
     * The ONLY way client mods write the game's native UI. Generic: no
     * function is specific to one mod.
     *
     * Immediate mode: each call runs synchronously in the caller's context,
     * so a mod keeps its own timing (UX unchanged). Element writes (ui_*)
     * must be called on the game thread (any REFramework frame/update
     * callback or a game method hook running on it); otherwise they return
     * SF6CORE_ERR_WRONG_THREAD and write nothing. Data operations (obj_*,
     * list_*, dict_*) may run in any thread a game hook runs on.
     *
     * Every write goes through the same guard chain:
     *   1. kill switch / client disabled by the breaker -> ERR_DISABLED
     *   2. proof-of-life: object non-null and of the expected type (type
     *      definition check; NOT is_managed_object, which rejects clones)
     *   3. quarantine: an (object, operation) that faulted once is never
     *      attempted again -> ERR_FAULTED (a REFramework-"caught" fault is a
     *      crash precursor, 2026-10-01 23:38)
     *   4. compare-before-write: the current value is read first; an
     *      identical value is not written (R7) -> SF6CORE_OK
     *   5. the engine call, under SEH, with managed-exception detection;
     *      a fault quarantines the (object, operation), counts toward the
     *      client's breaker (ADR-0008) and returns ERR_FAULTED
     *   6. managed reference fields are assigned with engine semantics:
     *      add_ref(new) -> atomic exchange -> release(old) (R34)
     *
     * Objects are raw managed-object pointers (void*), as REFramework hands
     * them out (Lua: obj:get_address()). Objects returned by obj_new,
     * obj_clone, list_get_range and ui_texture_load carry one reference owned
     * by the caller (never released by the core).
     */

    /* P2 text */
    SF6CoreStatus (SF6CORE_CALL *ui_set_text)(SF6CoreClient* client, void* text, const char* utf8);
    SF6CoreStatus (SF6CORE_CALL *ui_set_message_id)(SF6CoreClient* client, void* text, const uint8_t guid16[16]);
    SF6CoreStatus (SF6CORE_CALL *ui_get_message_id)(void* text, uint8_t out_guid16[16]);
    SF6CoreStatus (SF6CORE_CALL *ui_set_font_size)(SF6CoreClient* client, void* text, float w, float h); /* via.gui.Text.set_FontSize takes a via.Size */
    SF6CoreStatus (SF6CORE_CALL *ui_set_region_size)(SF6CoreClient* client, void* text, float w, float h);

    /* P3 colour / texture */
    SF6CoreStatus (SF6CORE_CALL *ui_set_color)(SF6CoreClient* client, void* ctrl, uint32_t rgba); /* set_Color + the 4 corner colours; rgba = raw via.Color.rgba value, unchanged */
    SF6CoreStatus (SF6CORE_CALL *ui_texture_load)(SF6CoreClient* client, const char* resource_path, void** out_holder);
    int32_t       (SF6CORE_CALL *ui_texture_ready)(void* holder);   /* 1 once loaded (>= 60 frames after creation) */
    SF6CoreStatus (SF6CORE_CALL *ui_set_texture)(SF6CoreClient* client, void* texture_ctrl, void* holder);

    /* P6 visibility / layout / input */
    SF6CoreStatus (SF6CORE_CALL *ui_set_visible)(SF6CoreClient* client, void* ctrl, int32_t visible);
    SF6CoreStatus (SF6CORE_CALL *ui_set_force_invisible)(SF6CoreClient* client, void* ctrl, int32_t on);
    SF6CoreStatus (SF6CORE_CALL *ui_set_position)(SF6CoreClient* client, void* ctrl, float x, float y, float z);
    SF6CoreStatus (SF6CORE_CALL *ui_set_scale)(SF6CoreClient* client, void* ctrl, float x, float y, float z);
    SF6CoreStatus (SF6CORE_CALL *ui_set_size)(SF6CoreClient* client, void* ctrl, float w, float h);
    SF6CoreStatus (SF6CORE_CALL *ui_set_block_input)(SF6CoreClient* client, void* agent, int32_t block);

    /* P4 clone a row (see SF6CoreRowCloneDesc) */
    SF6CoreStatus (SF6CORE_CALL *ui_clone_row)(SF6CoreClient* client, const SF6CoreRowCloneDesc* desc, void** out_ctrl);

    /* Guarded generic invoke, for the native calls that are part of driving
     * a screen but have no dedicated primitive (owner repaints such as
     * SetMessageColor, set_IsDisable, set_MinNum...). method_sig = name or
     * full signature ("SetColor(System.Int32)"). out may be NULL. */
    SF6CoreStatus (SF6CORE_CALL *obj_invoke)(SF6CoreClient* client, void* obj, const char* method_sig,
                                             const SF6CoreArg* args, uint32_t n_args, SF6CoreArg* out);

    /* P1 data injection into native data-driven lists */
    void*         (SF6CORE_CALL *obj_new)(SF6CoreClient* client, const char* type_name);
    void*         (SF6CORE_CALL *obj_clone)(SF6CoreClient* client, void* obj);   /* MemberwiseClone */
    SF6CoreStatus (SF6CORE_CALL *obj_set_i64)(SF6CoreClient* client, void* obj, const char* field, int64_t v);   /* any integer/enum/bool field width */
    SF6CoreStatus (SF6CORE_CALL *obj_set_f64)(SF6CoreClient* client, void* obj, const char* field, double v);    /* float or double field */
    SF6CoreStatus (SF6CORE_CALL *obj_set_string)(SF6CoreClient* client, void* obj, const char* field, const char* utf8);
    SF6CoreStatus (SF6CORE_CALL *obj_set_ref)(SF6CoreClient* client, void* obj, const char* field, void* value); /* managed assignment (R34): as the game's own stores, a refcounted target gets add_ref(new) / exchange / release(old), a local target (negative refcount) a plain store */
    SF6CoreStatus (SF6CORE_CALL *obj_set_color)(SF6CoreClient* client, void* obj, const char* field, uint32_t rgba); /* via.Color (4-byte rgba) value field, raw value */
    SF6CoreStatus (SF6CORE_CALL *list_add)(SF6CoreClient* client, void* list, void* item);
    SF6CoreStatus (SF6CORE_CALL *list_set_item)(SF6CoreClient* client, void* list, int32_t index, void* item);
    void*         (SF6CORE_CALL *list_get_range)(SF6CoreClient* client, void* list, int32_t start, int32_t count);
    SF6CoreStatus (SF6CORE_CALL *dict_add)(SF6CoreClient* client, void* dict, int64_t key, void* value);
    int32_t       (SF6CORE_CALL *dict_contains)(void* dict, int64_t key);

    /* Read-only queries shared by all clients */
    void*         (SF6CORE_CALL *ui_find_child)(void* root, const char* name, int32_t max_depth);
    void*         (SF6CORE_CALL *ui_find_agent)(const char* gameobject_name);

    /* Diagnostics */
    SF6CoreStatus (SF6CORE_CALL *get_display_stats)(SF6CoreClient* client, SF6CoreDisplayStats* out);

    /* -- Increment 4: Discovery service (ADR-0012, append-only) ----------- */

    /* Agent registry: all agents whose GameObject has this name, in
     * _Entries order. Registry rebuilt lazily (only when _version/_size
     * changes). Each returned pointer is proof-of-life validated. */
    uint32_t      (SF6CORE_CALL *ui_agents)(const char* gameobject_name, void** out, uint32_t max);

    /* Per-name change counter: increments when the set of agents with that
     * name changes (appears, disappears, address changes). Returns 0 for
     * an unknown name. */
    uint32_t      (SF6CORE_CALL *ui_agents_gen)(const char* gameobject_name);

    /* Global change counter: increments when any name's agent set changes. */
    uint32_t      (SF6CORE_CALL *ui_registry_gen)(void);

    /* Path-based cached lookup: on first call, walks the tree in find_name
     * order (the node, its child subtree, then its next siblings, depth
     * limit 8 on child steps) and records the move sequence (child/next).
     * On subsequent calls, follows the moves from the live root and checks
     * the name at the end; full walk only when that fails. Only objects
     * reached from the live root are touched. Bounded cache (1024 entries,
     * cleared when full). */
    void*         (SF6CORE_CALL *ui_find_cached)(void* root, const char* name);

    /* One walk returning the first match of each name in find_name order.
     * out[i] is NULL if names[i] was not found. Paths are recorded for
     * later ui_find_cached calls. Returns the number found.
     * n is capped at 32: only the first 32 names are searched. out[]
     * must have at least n entries; ALL n entries are zeroed before the
     * walk so callers never read garbage even for indices beyond 32. */
    uint32_t      (SF6CORE_CALL *ui_find_many)(void* root, const char* const* names,
                                                uint32_t n, void** out);

    /* ZenMode-style element hiding: Lua-pattern matching (%d, %d+ plus
     * literals, unanchored substring), ALL matching children at EVERY
     * segment level (fan-out), applied per-frame for owners sighted in the
     * last 2 frames. Compare-before-write makes repeated applies cheap.
     * Does NOT change the semantics of set_element_hidden.
     * pattern_segments is an array of n_segments pattern strings.
     * MUST be called on the game thread (returns ERR_WRONG_THREAD otherwise).
     * The ZenMode client queues changes from its ImGui panel and applies
     * them in its frame callback. */
    SF6CoreStatus (SF6CORE_CALL *set_element_hidden_zen)(
        SF6CoreClient* client,
        const char*    gui_owner_name,
        const char* const* pattern_segments,
        uint32_t       n_segments,
        int32_t        hidden);

    /* -- Increment 5: Bridge extensions + rules suspend (append-only) ----- */

    /* Query any client's state by id. Returns SF6CoreClientState, or -1
     * if no client with that id is registered. Read under the registry
     * mutex. */
    int32_t       (SF6CORE_CALL *client_state_by_id)(const char* client_id);

    /* Register a native C function callable from Lua as
     * SF6Core.clients[client_id].<name>(...). NULL fn unregisters that
     * name. Max name length 63 chars. See SF6CoreLuaFn doc for rules. */
    SF6CoreStatus (SF6CORE_CALL *lua_register_fn)(
        SF6CoreClient* client,
        const char*    name,
        SF6CoreLuaFn   fn,
        void*          user);

    /* Suspend / resume this client's element-hide rules (both
     * set_element_hidden and set_element_hidden_zen). While suspended,
     * the commit phase skips all of the client's rules entirely: no
     * write, no restore. Resuming re-applies on the next frame for
     * sighted owners. Mirrors ZenMode.lua doing nothing during a
     * replay.
     * MUST be called on the game thread (returns ERR_WRONG_THREAD otherwise). */
    SF6CoreStatus (SF6CORE_CALL *set_element_rules_suspended)(
        SF6CoreClient* client,
        int32_t        suspended);

    /* -- Increment 6: native option dialogs (ADR-0013, append-only) ------ */

    /* Callbacks of this client's groups and entries (copied). The engine's
     * hooks are installed on the first call of any client, on the next
     * frame. ERR when the engine could not be installed. */
    SF6CoreStatus (SF6CORE_CALL *opt_set_callbacks)(SF6CoreClient* client, const SF6CoreOptCallbacks* cb);
    /* A group = one page of the window. key NULL/"" = none (the title keys
     * the page). Returns the group id, -1 on failure. */
    int64_t       (SF6CORE_CALL *opt_group)(SF6CoreClient* client, const char* key, const char* title, const char* desc);
    /* New title / description, applied at the next build. */
    SF6CoreStatus (SF6CORE_CALL *opt_group_def)(SF6CoreClient* client, int64_t group, const char* title, const char* desc);
    SF6CoreStatus (SF6CORE_CALL *opt_remove_group)(SF6CoreClient* client, int64_t group);
    /* Returns the entry id, -1 on failure. */
    int64_t       (SF6CORE_CALL *opt_entry)(SF6CoreClient* client, int64_t group, const SF6CoreOptEntryDesc* desc);
    SF6CoreStatus (SF6CORE_CALL *opt_rebuild)(SF6CoreClient* client);
    SF6CoreStatus (SF6CORE_CALL *opt_ensure_built)(SF6CoreClient* client);
    /* Open the window on the page `title` (training menu style); focus =
     * the row to focus, -1 = default. Ignored while the window is open. */
    SF6CoreStatus (SF6CORE_CALL *opt_open_menu)(SF6CoreClient* client, const char* title, int32_t focus);
    /* Change page while the window is open (SF6CORE_OPT_NAV_* flags). */
    SF6CoreStatus (SF6CORE_CALL *opt_navigate)(SF6CoreClient* client, const char* key, int32_t flags, int32_t focus);
    SF6CoreStatus (SF6CORE_CALL *opt_close)(SF6CoreClient* client);
    /* Queries (game thread). */
    int32_t       (SF6CORE_CALL *opt_window_open)(void);
    void*         (SF6CORE_CALL *opt_current_param)(void);
    void*         (SF6CORE_CALL *opt_parent_param)(void);
    int64_t       (SF6CORE_CALL *opt_focused_entry)(void);
    void*         (SF6CORE_CALL *opt_row_control)(int64_t entry, void* param);
    void*         (SF6CORE_CALL *opt_row_part)(int64_t entry);
    SF6CoreStatus (SF6CORE_CALL *opt_set_option_text)(SF6CoreClient* client, int64_t entry, int32_t index, const char* text);
    /* One-line state, for logs. Returns the length written (truncated to cap-1). */
    uint32_t      (SF6CORE_CALL *opt_status)(char* buf, uint32_t cap);

    /* -- Increment 7: effective selection (ADR-0014, append-only) -------- */

    /* A mod that dresses a fighter differently from what the game shows
     * (SlotsLoader's alias: the game and the network see DriveTech, the
     * fighter wears a slot) declares what the fighter really wears while it
     * does: fighter shown in costume `shown_costume` really wears
     * `real_costume`, colour `real_colour` (-1 = the colour the game shows).
     * real_costume < 0 clears the declaration. One declaration per
     * (fighter, shown_costume); the last call wins. */
    SF6CoreStatus (SF6CORE_CALL *sel_set_effective)(SF6CoreClient* client, int32_t fighter, int32_t shown_costume,
                                                    int32_t real_costume, int32_t real_colour);
    /* 1 when the fighter, seen by the caller in `costume` (the shown costume
     * or the real one), is declared to wear something else: *real_costume /
     * *real_colour receive it (*real_colour -1 = the colour the game shows).
     * 0 otherwise (outputs untouched). Any thread. */
    int32_t       (SF6CORE_CALL *sel_get_effective)(int32_t fighter, int32_t costume,
                                                    int32_t* real_costume, int32_t* real_colour);

    /* -- Increment 8: training pause menu (ADR-0016, append-only) ------------- */

    /* Pages are built and put into their strip by the core, on the game
     * thread, with the menu closed (every 60 frames in training, 5 s after
     * training starts); pm_page / pm_row / pm_remove only record what the next
     * pass does, from any thread. Texts and option labels change in place, at
     * once. The engine's hooks are installed on the first pm_set_callbacks of
     * any client, at the next core frame (no cost without clients). */

    /* Callbacks of this client (copied). ERR_DISABLED when the engine could
     * not be installed. */
    SF6CoreStatus (SF6CORE_CALL *pm_set_callbacks)(SF6CoreClient* client, const SF6CorePmCallbacks* cb);
    /* A page in the sub-page strip of the primary tab desc->primary_func.
     * Returns the page id, -1 on failure. */
    int64_t       (SF6CORE_CALL *pm_page)(SF6CoreClient* client, const SF6CorePmPageDesc* desc);
    /* A row at the end of one of the client's pages (13 rows at most per
     * page). Returns the row id, -1 on failure. */
    int64_t       (SF6CORE_CALL *pm_row)(SF6CoreClient* client, int64_t page, const SF6CorePmRowDesc* desc);
    /* New title / guide of a page (strip label, page guide) or a row, in place.
     * NULL = unchanged. */
    SF6CoreStatus (SF6CORE_CALL *pm_set_texts)(SF6CoreClient* client, int64_t page_or_row, const char* title, const char* guide);
    /* A spin's option labels, in place; the count shown follows n (at most the
     * row's capacity: labels past it are dropped; n == 0 shows one empty
     * option). A change of count while the page is shown rebuilds the page 2
     * frames later. */
    SF6CoreStatus (SF6CORE_CALL *pm_set_options)(SF6CoreClient* client, int64_t row, const char* const* labels, uint32_t n);
    /* Remove one of the client's pages (with its rows) or rows: taken out of
     * the menu at the next pass, texts released after. */
    SF6CoreStatus (SF6CORE_CALL *pm_remove)(SF6CoreClient* client, int64_t page_or_row);
    /* 1 while the page is the one the menu shows (live check of the menu's
     * rows), 0 otherwise. */
    int32_t       (SF6CORE_CALL *pm_page_shown)(int64_t page);
    /* The row's UIParts group (app.UIPartsGroup of the menu's row list) while
     * its page is shown, NULL otherwise. For decoration with the display API. */
    void*         (SF6CORE_CALL *pm_row_part)(int64_t row);
    /* One-line state for logs. Returns the length written (truncated to cap-1). */
    uint32_t      (SF6CORE_CALL *pm_status)(char* buf, uint32_t cap);
    /* The client row id carried by a TrainingMenuData the core built, or -1 (game row, unknown, not the caller's). */
    int64_t       (SF6CORE_CALL *pm_row_of)(SF6CoreClient* client, void* menu_data);

    /* -- Increment 9: GUI material texture (ADR-0019, append-only) ------------ */

    /* The texture variable `param` of a via.gui.Material (getMaterialValueT /
     * setMaterialValueT, by name). Game thread only: ERR_WRONG_THREAD elsewhere.
     * Probe with SF6CORE_HAS(api, ui_get_material_texture) (core >= 0.8.1). */

    /* Set the variable to `holder`, a holder from ui_texture_load (loaded:
     * ERR_NOT_READY before its 60 frames) or from ui_get_material_texture
     * (ERR_INVALID_ARG for any other holder). The variable must hold a texture
     * now (its proof of existence; ERR_NOT_FOUND otherwise). Same texture:
     * nothing written, SF6CORE_OK. Display guards: kill switch, closing,
     * breaker, live via.gui.Material check, quarantine, SEH. */
    SF6CoreStatus (SF6CORE_CALL *ui_set_material_texture)(SF6CoreClient* client, void* material, const char* param, void* holder);
    /* The holder the variable shows now, with one reference owned by the caller
     * (release it); the core accepts it back in ui_set_material_texture (to put
     * the game's texture back). ERR_NOT_FOUND (*out_holder NULL): no texture. */
    SF6CoreStatus (SF6CORE_CALL *ui_get_material_texture)(SF6CoreClient* client, void* material, const char* param, void** out_holder);

    /* -- Increment 10: texture rectangle, texture state, plain clone (ADR-0020 amendment 1, append-only) --
     *
     * Probe with SF6CORE_HAS(api, ui_clone_control) (core >= 0.8.2). Applied at once, like every display op. */

    /* A via.gui.Texture in texture mode on a rectangle of `holder`'s texture: set_AssetType(Texture),
     * setTexture(holder), set_UVType(UV), u / v / w / h in ratio units (0..1 of the texture). `holder`: from
     * ui_texture_load and loaded (ERR_NOT_READY during its 60 frames) or from ui_get_texture_state; any other holder
     * ERR_INVALID_ARG. What already matches is not written (all of it: SF6CORE_OK, nothing written). Size, colour and
     * position stay the client's (ui_set_size / ui_set_color / ui_set_position). Game thread only
     * (ERR_WRONG_THREAD elsewhere). Display guards: kill switch, closing, breaker, live via.gui.Texture check,
     * quarantine, SEH. A method missing on the type: ERR_NOT_FOUND (logged once). */
    SF6CoreStatus (SF6CORE_CALL *ui_set_texture_rect)(SF6CoreClient* client, void* texture_ctrl, void* holder,
                                                      float u, float v, float w, float h);
    /* What a via.gui.Texture shows now (SF6CoreTextureState; out->struct_size set by the caller), so that a client
     * can put it back. Game thread only. */
    SF6CoreStatus (SF6CORE_CALL *ui_get_texture_state)(SF6CoreClient* client, void* texture_ctrl, SF6CoreTextureState* out);
    /* A copy of a plain element (a via.gui control without UIParts: Rect, Texture...; rows: ui_clone_row) named
     * `name`, added as the last child of parent_ctrl: drawn over its siblings, under the parent's later siblings.
     * The copy is not a managed object (R35): no reference to take or release (a reference count on it crashed the
     * game, R19), it lives and dies with the parent's tree; find it again by name (ui_find_child). It is checked
     * before it is attached (the template's type, the name asked: ERR_NOT_READY otherwise, nothing attached) and
     * after (its parent: ERR_FAULTED otherwise). Advisory thread check, as ui_clone_row. */
    SF6CoreStatus (SF6CORE_CALL *ui_clone_control)(SF6CoreClient* client, void* template_ctrl, void* parent_ctrl,
                                                   const char* name, void** out_ctrl);

    /* -- Increment 11: option rows in a section of the game's Options screen (ADR-0021, append-only) --
     *
     * Probe with SF6CORE_HAS(api, opt_group_place) (core >= 0.9.0). */

    /* The group's entries become rows of an existing section of the game's Options screen instead of a page of the
     * core's window: tab = app.Option.TabType (1 = Interface), section = app.Option.GroupType of the section (290 =
     * OthersSettings_Interface, "Other Settings"); -1, -1 = back to the core's window. Applied at the next build
     * (opt_rebuild + opt_ensure_built, or the first build). Same entries, values and on_value as a page (choice
     * 1-based, slider raw); buttons of a placed group are not shown. The game never loads, resets or saves these
     * rows: the client stores the value itself. ERR_NOT_FOUND: not one of the client's groups. */
    SF6CoreStatus (SF6CORE_CALL *opt_group_place)(SF6CoreClient* client, int64_t group, int32_t tab, int32_t section);

    /* -- Increment 12: a client sets one of its entries' values (append-only) --
     *
     * Probe with SF6CORE_HAS(api, opt_set_value) (core >= 0.9.8). */

    /* The entry's value as its client sets it (choice 1-based, slider raw): stored, and written to the game's unit with a
     * refresh, so that a row on screen shows it at once. on_value is not called for it. ERR_NOT_FOUND: not one of the
     * client's entries; ERR_INVALID_ARG: a button, or a value out of its range. Game thread. */
    SF6CoreStatus (SF6CORE_CALL *opt_set_value)(SF6CoreClient* client, int64_t entry, int64_t value);

    /* -- Increment 13: a client's section in the left list of a game Options tab, its right side the client's page --
     *
     * Probe with SF6CORE_HAS(api, opt_section_place) (core >= 0.9.9). The section is a group of the client
     * (opt_group: its title is the left list's line, its description the screen's description line; opt_group_def
     * changes both in place). It has no rows: the game shows nothing on the right for it, the client draws its page
     * there. Game thread. */

    /* The group becomes a section of the left list of tab `tab` (app.Option.TabType, 1 = Interface), just above the
     * section whose app.Option.GroupType is before_section (290 = Other Settings; -1 = at the end of the tab). It shows
     * from the next time the game fills that tab's left list (entering the tab). Never loaded, reset or saved by the
     * game. -1, -1 = no section any more. ERR_NOT_FOUND: not one of the client's groups; ERR_INVALID_ARG: tab -1 with
     * a section, or a group placed with opt_group_place; ERR_DISABLED: the option service could not be installed. */
    SF6CoreStatus (SF6CORE_CALL *opt_section_place)(SF6CoreClient* client, int64_t group, int32_t tab, int32_t before_section);
    /* This frame's state of the section (SF6CoreOptSectionState, out->struct_size set by the caller).
     * ERR_NOT_FOUND: not one of the client's sections. Before the game side knows it: SF6CORE_OK, all 0. */
    SF6CoreStatus (SF6CORE_CALL *opt_section_state)(SF6CoreClient* client, int64_t group, SF6CoreOptSectionState* out);
    /* hold 1: the client's page takes the screen's input (the screen's agent is blocked; while a section is held the
     * left list's Back is swallowed as well, should the block leak). Only while the section is shown
     * (ERR_NOT_READY otherwise). hold 0: given back; call it once every key the page read is up, or the game gets
     * that key too. The core gives it back by itself when the screen goes, when the section is removed, or when
     * its option hooks are switched off. */
    SF6CoreStatus (SF6CORE_CALL *opt_section_hold)(SF6CoreClient* client, int64_t group, int32_t hold);

    /* -- Increment 14: a client's section whose right side is the game's own sub list holding its entries (append-only) --
     *
     * Probe with SF6CORE_HAS(api, opt_section_place_rows) (core >= 0.9.10). Game thread. */

    /* As opt_section_place (same place in the left list, same texts from the group's title and description, the same
     * opt_section_state, -1, -1 = no section any more), but the section's right side is the game's own sub list, filled
     * and run by the game as for its own sections: the group's entries are its rows (SF6CORE_OPT_CHOICE: title, desc =
     * the screen's description line while the row is focused, options[] cycled by Left / Right, value 1-based;
     * SF6CORE_OPT_SLIDER as a placed row; buttons are not shown). Confirm on the section moves the cursor into its rows,
     * Back brings it back: no hold (opt_section_hold 1 = ERR_INVALID_ARG), no client page.
     * on_value for every change the player makes (read every frame while the cursor is in its rows); opt_set_value shows
     * on the row at once; opt_group_def and opt_set_option_text change texts in place. Entries added later become rows
     * at the next build (opt_rebuild + opt_ensure_built), shown from the game's next fill of the right list (the cursor
     * coming onto the section). At most one row per part of the game's sub list (25 read 08/11): the entries past it
     * are not shown (logged). The game never loads or saves these rows: the client stores the values itself. The game's
     * "Restore Default Settings" (its button and prompt) gives each row its entry's default (has_default / default_value
     * of SF6CoreOptEntryDesc, else choice 1, slider min_val), shown at once, with on_value for each row that changed.
     * opt_section_state's focused_entry: the entry under the right list's cursor. ERR_NOT_FOUND: not one of the client's
     * groups; ERR_INVALID_ARG: tab -1 with a section, or a group placed with opt_group_place; ERR_DISABLED: the option
     * service could not be installed. */
    SF6CoreStatus (SF6CORE_CALL *opt_section_place_rows)(SF6CoreClient* client, int64_t group, int32_t tab, int32_t before_section);

    /* -- Increment 15: GUID texts of a client (append-only) --
     *
     * Probe with SF6CORE_HAS(api, obj_set_guid) (core >= 0.9.14). The game draws most of its texts from a message GUID
     * (app.helper.hMsg.GetMessage(System.Guid)); the core owns the one hook on it in the process. A client gets GUIDs of
     * its own from it, each answering its text, and writes them into the game's System.Guid fields (titles, row names,
     * guide lines). Any thread. The texts stay until the client releases them or unregisters. The hook is installed on
     * the first text_new of any client (ERR_NOT_READY before the core's init, ERR_DISABLED when it cannot be installed).
     * Hot path: GetMessage sees every message of the UI; a text costs one table entry, a miss one lookup. */

    /* A FRESH GUID answering `utf8` (never reused, even for the same text: reusing one crashed), into out_guid16. */
    SF6CoreStatus (SF6CORE_CALL *text_new)(SF6CoreClient* client, const char* utf8, uint8_t out_guid16[16]);
    /* New text for one of the client's GUIDs, in place. ERR_NOT_FOUND: not one of the client's. */
    SF6CoreStatus (SF6CORE_CALL *text_set)(SF6CoreClient* client, const uint8_t guid16[16], const char* utf8);
    /* Forget one of the client's GUIDs (GetMessage gives the game's own answer for it again). ERR_NOT_FOUND: not the client's. */
    SF6CoreStatus (SF6CORE_CALL *text_release)(SF6CoreClient* client, const uint8_t guid16[16]);
    /* Write 16 bytes into a System.Guid field of a managed object, with the obj_set_* guards (the field must be a
     * System.Guid; the same value is not written again). Any GUID: one of text_new's, or a value read before to put back. */
    SF6CoreStatus (SF6CORE_CALL *obj_set_guid)(SF6CoreClient* client, void* obj, const char* field, const uint8_t guid16[16]);

    /* -- Increment 16: a draw observer on every REFramework (append-only) --
     *
     * Probe with SF6CORE_HAS(api, gui_draw_observe) (core >= 0.9.25). REFramework's plugin callback
     * on_pre_gui_draw_element only exists from plugin API 1.14 on (1.5.8 and older have 1.10); every REFramework
     * has a Lua one, paused online. The core holds the one callback and calls the observers from it, through the plugin
     * API when it has it, else through its own native hook of the game's GUI draw (the call REFramework itself hooks for
     * that callback; online as offline). An observer: the
     * rendering thread, for every GUI element about to be drawn (element: its via.gui.GUI component; context: the game's primitive context); it returns
     * 0 when that element must not be drawn this frame. Every observer sees every element. out_route (may be null): 1 = the plugin
     * API, 2 = the core's own hook, 0 = asked before the core's own start (kept: called once the core chose its route). ERR_DISABLED: neither route (the game's GUI draw not found); ERR_INVALID_ARG: no fn, or 8 observers already. The
     * observer stays until the client unregisters. */
    SF6CoreStatus (SF6CORE_CALL *gui_draw_observe)(SF6CoreClient* client, int32_t (*fn)(void* element, void* context), int32_t* out_route);

    /* -- Increment 17: a client's row in a game page of the training pause menu (append-only) --
     *
     * Probe with SF6CORE_HAS(api, pm_game_row) (core >= 0.9.38). */

    /* A spin row in the game page desc->page_func (SF6CorePmGameRowDesc), inserted into that page's own row list by
     * the install pass (menu closed) where desc->place says (the end, after the page's last spin, or
     * before one of the game's rows; rows at the same place in the order they were asked).
     * The same row as pm_row's spin: spin_value / on_spin / on_confirm / hints, pm_set_options, pm_set_texts,
     * pm_remove (out at the next pass, the game's rows as they were), pm_row_of, pm_row_part. Put back after the game
     * rebuilds its menu data. No on_page_shown for a game page. Returns the row id, -1 on failure (logged): not a
     * spin, page_func <= 0 or 345, a capacity out of 1..64, or the page known full (13 rows at most, the game's
     * included; a page found full at the pass leaves the last rows out, logged). A page_func found nowhere, or naming
     * a primary tab with sub-pages, leaves the row waiting (logged). Any thread. */
    int64_t       (SF6CORE_CALL *pm_game_row)(SF6CoreClient* client, const SF6CorePmGameRowDesc* desc);

    /* -- Increment 18: child rows in the game's in-place list, X on a row, the move picker borrowed (append-only) --
     *
     * Probe with SF6CORE_HAS(api, pm_pick_borrowed) (core >= 0.9.43). The callbacks are on_x / on_child / on_pick of
     * SF6CorePmCallbacks (appended). See docs/PAUSE_MENU.md, "Child rows" and "The move picker borrowed". */

    /* A child row of the client's spin row `parent`, after its other children (20 at most since core 0.9.48, 8 before; the in-place list shows 14). Built by the core on the game
     * thread; shown in the game's in-place list under the parent when pm_child_open opens it. pm_set_texts takes its id.
     * Returns the child id, -1 on failure (logged). Any thread. */
    int64_t       (SF6CORE_CALL *pm_child_row)(SF6CoreClient* client, int64_t parent, const SF6CorePmChildDesc* desc);
    /* A child's value: NUMBER: `number` (clamped to its range, put on its step); VALUE: the text `text`, or, when
     * `guid16` is not NULL, a game message GUID (the game shows that message in the player's language). Shown at once
     * when the list is open. Any thread. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_set)(SF6CoreClient* client, int64_t child, int32_t number, const char* text,
                                               const uint8_t* guid16);
    /* Opens the in-place list of `parent`'s children, at the next core frames (game thread), when the menu shows the
     * parent row focused and no other list, dialog or picker is up; on_child(parent, OPENED) then. ERR_NOT_FOUND: not a
     * row of the client with children; ERR_NOT_READY: the menu is not up. pm_child_close closes it (on_child CLOSED). */
    SF6CoreStatus (SF6CORE_CALL *pm_child_open)(SF6CoreClient* client, int64_t parent);
    SF6CoreStatus (SF6CORE_CALL *pm_child_close)(SF6CoreClient* client);
    /* The game's reversal move picker (Reversal Settings' action list: Normal Moves, Unique Attacks, Special Moves...),
     * borrowed: opened at the next core frames over the pause menu (an open in-place list is closed first and opened
     * again after), the picked entry reported through on_pick instead of being written into the dummy's reversal row;
     * every reversal row of every fighter is read before and put back after (on_pick's `restored`). The picker lists the
     * moves of `fighter_id` when it is one of the two fighters on screen (core 0.9.43: the game's own lookup of the dummy's
     * lists is made again for the other player), the dummy's otherwise; on_pick's fighter_id says whose. Returns a ticket (> 0), -1 when a borrow is already up or the
     * menu is not (logged). Any thread. */
    int64_t       (SF6CORE_CALL *pm_pick_open)(SF6CoreClient* client, int32_t fighter_id);
    /* 1 while a borrow is up (from the open to the put-back), 0 otherwise: other clients that react to the game's
     * reversal picker or to SetReversalData (the Recording Manager) leave it alone meanwhile. Any thread. */
    int32_t       (SF6CORE_CALL *pm_pick_borrowed)(void);
    /* Core 0.9.43, second part (appended: probe with SF6CORE_HAS(api, pm_child_window)): `parent`'s children are shown in
     * the game's own framed window (the one Environment Settings > Character-Specific Settings opens, TrainingManager
     * MenuType ALL) titled `title`, instead of the in-place list: pm_child_open then opens that window, Back closes it
     * (on_child OPENED / CLOSED as for the list). In the window a NUMBER child is the game's slider row (min..max by step,
     * the unit after the number) and a VALUE child the game's bracket row (CHARACTER_CHANGE, one field; Confirm reaches the
     * client as CONFIRMED, left / right do nothing; core 0.9.79: pm_child_arrows). The window is the game's shared one, drawn as the game draws it (its
     * frame, title place and value column unchanged); every position, region, visibility and Param field the core changed in
     * it is noted and put back once it closes. Call it before the first pm_child_open (any thread). ERR_NOT_FOUND: not a
     * spin row of the client. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_window)(SF6CoreClient* client, int64_t parent, const char* title);
    /* In the framed window (pm_child_window), Confirm on the VALUE child `child` opens the game's reversal move picker (borrowed,
     * as pm_pick_open: nothing of the game's reversal data changes) for `fighter_id`, at once and from the row's own decide (the
     * game refuses the picker over its window: the window is closed in that decide and opened again on the same row once the
     * picker is gone); on_pick then reports it with ticket = `child`. fighter_id <= 0: Confirm
     * only sends CONFIRMED. Call it again when the fighter changes. pm_pick_open is refused while the window is up (the core
     * never closes the game's window itself). Any thread. ERR_NOT_FOUND: not a VALUE child of the client. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_pick)(SF6CoreClient* client, int64_t child, int32_t fighter_id);

    /* -- Core 0.9.44 (appended: probe with SF6CORE_HAS(api, pm_pick_tabs)) --
     * The tabs a borrowed move picker offers: `type_mask` bit n = app.training.ReversalType n (0 Normal Moves, 1 Unique Attacks,
     * 2 Special Moves, 3 Super Arts, 4 Record, 5 Common Actions), in the game's order. The borrowed picker then shows those tabs
     * only: its strip, page dots and LB / RB as the game's own strip for that count (3 or 4 tabs: the Avatar Room's 3-label
     * strip; 5: the game's 5-label strip). The game's own picker is never changed: its tab list is given back when the borrow
     * ends. `child` = a VALUE child of the client (its pm_child_pick borrows), or 0 for the client's pm_pick_open borrows.
     * 0 or 0x3F = the game's six tabs (the default). ERR_INVALID_ARG: Normal Moves missing, Record in, fewer than 3 tabs, or a
     * bit past 5; ERR_NOT_FOUND: not a VALUE child of the client. When the dummy's reversal row the picker opens for holds a
     * move of a tab left out, the picker opens on Normal Moves. Call it again when the list changes (a fighter change). Any
     * thread. */
    SF6CoreStatus (SF6CORE_CALL *pm_pick_tabs)(SF6CoreClient* client, int64_t child, uint32_t type_mask);

    /* -- Core 0.9.45 (appended: probe with SF6CORE_HAS(api, pm_child_x)) --
     * X on the child `child` in the framed window (pm_child_window), any kind of child: the game's guide bar shows X with `word`,
     * and X (or Select: the game's window runs one code for both) on that row sends on_child(child, SF6CORE_PM_CHILD_X, 0) (game
     * thread, the core's frame). word NULL or "" = X does nothing on that row (the default). close_menu 1: the window then the
     * game's pause menu close on that X, as Back then Start close them (TrainingManager.CloseMenu(ALL), CloseMenu(MAIN), inside
     * the game's own X handling of its window; the on_child arrives while they close); the menu reopens on its page. Call it again
     * whenever the row's X changes. Any thread. ERR_NOT_FOUND: not a child of the client. See docs/PAUSE_MENU.md, "X on a row of
     * the framed window". */
    SF6CoreStatus (SF6CORE_CALL *pm_child_x)(SF6CoreClient* client, int64_t child, const char* word, int32_t close_menu);
    /* The entry the move picker borrowed from the VALUE child `child` (pm_child_pick) opens on: `type` its tab
     * (app.training.ReversalType), `skill` the entry's index in that tab, `level` its level (a special's strength place, 0
     * otherwise), as the picker opens on the dummy's own reversal move: that tab, the cursor on that entry. The dummy's row the
     * picker reads is given that entry right after the picker's Created and put back with the other reversal rows when the borrow
     * ends. type -1 = the game's own (the dummy's row, the default); a tab the borrow does not offer (pm_pick_tabs) = the game's
     * own, logged. Call it again whenever the row's move changes. Any thread. ERR_NOT_FOUND: not a VALUE child of the client;
     * ERR_INVALID_ARG: type past 5, or a negative skill / level with a type. */
    SF6CoreStatus (SF6CORE_CALL *pm_pick_focus)(SF6CoreClient* client, int64_t child, int32_t type, int32_t skill, int32_t level);

    /* -- Core 0.9.46 (appended: probe with SF6CORE_HAS(api, pm_shortcut)) --
     * A Training shortcut of the client in the game's own Training > Shortcut Settings: the game lists it after its own, the
     * player binds it there as the game's (a pad button, a key, Function held, on / off), and the game's input check sends
     * on_shortcut(id, SF6CORE_SHORTCUT_TRIGGER / RELEASE) for it (pm_set_callbacks' on_shortcut). Nothing is bound at first
     * (off). The game's save never holds it: it is taken out of the game's shortcut data before each save or rebuild of that
     * data and put back after; the player's binding is kept by `key` in reframework/data/sf6core/shortcuts.json. Needs the
     * pause-menu engine (pm_set_callbacks). Returns the id (> 0), -1 refused (logged: no key / title, a key taken, 16 at most).
     * Any thread. See docs/PAUSE_MENU.md, "Training shortcuts". */
    int64_t       (SF6CORE_CALL *pm_shortcut)(SF6CoreClient* client, const SF6CoreShortcutDesc* desc);
    /* The game's shortcut notice: `text` in the message the game shows at the bottom right when one of its own shortcuts
     * changes a setting (the guard setting's, the counter setting's), queued after the game's own. Shown by the core's frame,
     * Training only (ERR_NOT_READY past 8 queued). Any thread. */
    SF6CoreStatus (SF6CORE_CALL *pm_notice)(SF6CoreClient* client, const char* text);
    /* -- Core 0.9.49 (appended: probe with SF6CORE_HAS(api, pm_child_slot)) --
     * A SLOT child's row (SF6CORE_PM_CHILD_SLOT): its switch On (on != 0) or Off, the centre text (a move's name, "Empty"), the right
     * text ("Random Selection Rate 1") and the east text ("Delay: 5F"); NULL leaves a text as it is. Its title is the row's name
     * ("Slot 1": pm_child_row's desc.title, pm_set_texts). Shown at once when the window is up. ERR_NOT_FOUND: not a SLOT child of
     * the client. Any thread. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_slot)(SF6CoreClient* client, int64_t child, int32_t on, const char* center, const char* right,
                                                const char* east);
    /* A NUMBER child's labels (core 0.9.49): n texts, one per value from its min (n = max - min + 1); in the framed window the row is
     * then a choice between arrows (left / right, wrapping), its label centred between them, no gauge. on_child(CHANGED) gives the
     * number as before. ERR_NOT_FOUND: not a NUMBER child of the client; ERR_INVALID_ARG: n does not match its range. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_labels)(SF6CoreClient* client, int64_t child, const char* const* labels, int32_t n);

    /* -- Core 0.9.51 (appended: probe with SF6CORE_HAS(api, pm_tab)) --
     * A primary section of the client (SF6CorePmTabDesc): a tab of the game's own top strip, built by the game from its data (its
     * name, its page dot, LB / RB, its rows) and placed right after the game's tab desc->after_func. Its rows, in order, 13 at
     * most: pm_child_row with the section's id as the parent, NUMBER (the game's slider row; with pm_child_labels a choice between
     * arrows) or SLOT (the game's Reversal Settings slot row: Y on_child Y, Confirm CONFIRMED and the move picker with
     * pm_child_pick / pm_pick_tabs / pm_pick_focus, X the slot's own window when it has rows of its own: pm_child_row with the
     * slot as the parent), as in the framed window; VALUE rows are not offered there. pm_child_set / pm_child_slot /
     * pm_child_labels / pm_set_texts (the section's id: its name and guide) as for a child. Put in by the core with the menu
     * closed; a section without rows is not put in. Returns the id, -1 refused (logged). Any thread. See docs/PAUSE_MENU.md,
     * "A primary section". */
    int64_t       (SF6CORE_CALL *pm_tab)(SF6CoreClient* client, const SF6CorePmTabDesc* desc);
    /* The section's state: 1 in the game's menu (put in at least once), 0 not yet (the engine starting, training not reached),
     * -1 left out (a hook it needs was refused or is missing, or the engine is off: the reason logged once). A client keeps
     * another way to its settings for -1. Any thread. */
    int32_t       (SF6CORE_CALL *pm_tab_state)(int64_t tab);

    /* -- Core 0.9.52 (appended: probe with SF6CORE_HAS(api, pm_hud_play)) --
     * The game's own PLAY icon of Training (the HUD entry TrainingManager.HUDType.PLAYING, the icon a replay playback shows top-left,
     * in its icon-only state) shown (on != 0) or taken away (0) for the client, by the game's own calls (RequestViewHUD /
     * RequestHideHUD); held shown against the game's per-frame replay check while on. Applied by the core's frame (game thread).
     * Training only; the client takes it away when it stops (and before leaving Training). ERR_DISABLED: the hook that holds it was
     * refused (R18) or is missing (logged once): no icon. Any thread. Core 0.9.52 also takes a shortcut's id in pm_set_texts (its
     * name and guide in the game's Shortcut Settings). */
    SF6CoreStatus (SF6CORE_CALL *pm_hud_play)(SF6CoreClient* client, int32_t on);

    /* -- Core 0.9.52 (appended: probe with SF6CORE_HAS(api, pm_child_confirm)) --
     * A child row's guide-bar word for Confirm changed (desc.confirm of pm_child_row: a language change); NULL or "" = none. Read by
     * the guide bar the next time it asks for the row. Any thread. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_confirm)(SF6CoreClient* client, int64_t child, const char* word);

    /* -- Core 0.9.61 (appended: probe with SF6CORE_HAS(api, pm_child_closes)) --
     * What Confirm on the BUTTON row `child` of a section button's window (SF6CORE_PM_CHILD_BUTTON) closes, `what` an SF6CorePmClose:
     * nothing, the window (the default) or the window and the pause menu. Closed inside the game's own decide of that row
     * (TrainingManager.CloseMenu(ALL), then CloseMenu(MAIN)); on_child CONFIRMED arrives while they close. Any thread.
     * ERR_NOT_FOUND: not a BUTTON child of the client; ERR_INVALID_ARG: `what` out of range. */
    SF6CoreStatus (SF6CORE_CALL *pm_child_closes)(SF6CoreClient* client, int64_t child, int32_t what);

    /* -- Core 0.9.65 (appended: probe with SF6CORE_HAS(api, guide_entry)) --
     * An entry of the client's on the game's guide bar (the key guide at the bottom of the screen, the InputGuide on screen whose
     * bar has entries): "<the key's symbol> <word>", drawn as the game's own entries (a copy of the bar's item template: its font,
     * size, colour and icons), after the game's last entry, the game's gap away; several entries one after the other, in the order
     * (client, id). ASK IT EVERY FRAME IT IS WANTED: an entry not asked again within 3 frames is hidden on every bar (the resident
     * bar is shared by every screen). key: app.InputAssign.Digital.Id of the key (its symbol as the game writes it for the device
     * in use, pad or keyboard), or -1: `word` alone (it may hold the game's <ICON ...> tags). word: UTF-8, the client's own text
     * (translated by the client); NULL or "" takes the entry away at once. id: the client's number for the entry. Any thread; placed
     * by the core's frame, the copy made inside the guide bar's own update (R19). ERR_DISABLED: the guide bar's hook is missing or
     * was refused (logged once): no entry. See core/src/guide_entry.cpp. */
    SF6CoreStatus (SF6CORE_CALL *guide_entry)(SF6CoreClient* client, int32_t id, int32_t key, const char* word);

    /* -- Core 0.9.75 (appended: probe with SF6CORE_HAS(api, guide_entry_at)) --
     * guide_entry with a side: 0 = after the game's entries (guide_entry itself), 1 = at the bar's right end, right-aligned, as far
     * from the screen's right edge as the game's first entry is from its left edge; a second side-1 entry goes to the left of the
     * first. Same rules otherwise (ask it every frame; NULL or "" takes it away; one id per entry whatever its side).
     * ERR_INVALID_ARG: another side. */
    SF6CoreStatus (SF6CORE_CALL *guide_entry_at)(SF6CoreClient* client, int32_t id, int32_t key, const char* word, int32_t side);

    /* -- Core 0.9.78 (appended: probe with SF6CORE_HAS(api, name_scroll)) --
     * A long text never squeezed nor cut (Wael's rule, the Slots Loader's scroller made once here): `text`, a via.gui.Text the
     * client found this frame, keeps its full size and, when it is wider than its place, slides inside it (rests ~1.5 s at the
     * start, slides to the end, rests, comes back). Its place: between the arrows of its spin row when `row` is given (the row
     * control that holds p_MouseDecideOperable_L / _R, a margin inside each), its own region otherwise (row NULL). A text that
     * fits is left as the game has it.
     * ASK IT EVERY FRAME THE TEXT IS ON ITS SCREEN, from the client's frame callback (the game thread), after the client's own
     * write of its message. The core measures each message once (the text's fit off and its region wide for two frames), then
     * slides it by its Position and ScissorRect; it never writes the message. It puts everything back as found when the
     * message changes, when the text hides (ActualVisible), and at once on flags SF6CORE_SCROLL_RELEASE: a text the client
     * gives back while it lives on (its row returned to the game or to another owner), before the client restores what it
     * changed itself. A text not asked again is forgotten after 600 frames and never touched (R35: its screen closed). The
     * row's focus animation is followed (a sliding text it moves is put back after the game's LateUpdateBehavior).
     * Returns what the core holds on the text now (SF6CORE_SCROLL_*): while it is not NONE the client writes neither its
     * region, position, alignment nor fit. < 0: refused, -SF6CoreStatus (ERR_WRONG_THREAD off the game thread, ERR_TYPE not
     * a text, ERR_INVALID_ARG an unknown flag, ERR_DISABLED closing). The first call of a session answers NONE and starts the
     * service at the core's next frame. See core/src/name_scroll.cpp. */
    int32_t (SF6CORE_CALL *name_scroll)(SF6CoreClient* client, void* text, void* row, uint32_t flags);

    /* -- Core 0.9.79 (appended: probe with SF6CORE_HAS(api, pm_child_arrows)) --
     * The VALUE child `child` of a framed window (pm_child_window, or a section button's window) shown between the game's own arrows
     * (on != 0) or as before (0, the default: the bracket row, Confirm only). With arrows the row is the game's slider row laid out as a
     * choice (as a labelled NUMBER child, pm_child_labels: the arrows, the row's text centred between them, no gauge), the text the
     * child's value (pm_child_set); left / right on it, the row focused, send on_child(child, SF6CORE_PM_CHILD_STEP, -1 / +1), once per
     * step of the game's slider (a held key repeats as the game's own choices do); nothing moves by itself: the client answers with
     * pm_child_set (wrapping at its ends or not is the client's). Confirm stays as it was (CONFIRMED, the move picker of pm_child_pick).
     * The row's layout is the game's, made when the window opens: a change is laid out at the window's next opening (a move picker
     * borrowed from the row reports its pick before the window opens again, so an answer from on_pick is in it); while the window is
     * up, a row turned off sends no STEP at once. In the in-place list nothing changes. Any thread. ERR_NOT_FOUND: not a VALUE child of
     * the client. See docs/PAUSE_MENU.md, "Arrows on a value row". */
    SF6CoreStatus (SF6CORE_CALL *pm_child_arrows)(SF6CoreClient* client, int64_t child, int32_t on);

} SF6CoreAPI;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* SF6CORE_API_H */
