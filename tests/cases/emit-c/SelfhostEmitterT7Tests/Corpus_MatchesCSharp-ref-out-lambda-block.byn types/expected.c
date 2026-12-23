typedef struct byn_odyn_main__IFn__0 byn_odyn_main__IFn__0;
typedef struct byn_dyn_main__IFn__0 byn_dyn_main__IFn__0;
struct byn_vt_main__IFn__0 {
    int64_t (*invoke)(void* self, int64_t a0);
};
struct byn_dyn_main__IFn__0 {
    void* data;
    const struct byn_vt_main__IFn__0* vt;
};
struct byn_ovt_main__IFn__0 {
    struct byn_vt_main__IFn__0 m;
    void (*drop)(void* self);
    int64_t size;
    byn_str site;
};
struct byn_odyn_main__IFn__0 {
    void* data;
    const struct byn_ovt_main__IFn__0* vt;
};