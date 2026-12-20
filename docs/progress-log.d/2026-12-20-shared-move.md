## 2026-12-20: Arc and Mutex construction leak (Q1416)

LeakSanitizer on `run/arc-mutex-payload-drop` showed 111,400 bytes left: `t246Shared` copied every moved-in buffer and string into `byn_general` and never released the originals. Neon drafted `t246MoveToGeneral` (take `byn_general` buffers in place) and `t291ReleaseHelper` (release relocated strings at the last drop); golden on bt01 passed (7,816 cases), LeakSanitizer 0 bytes, ASan clean on all 12 `Arc`/`Mutex` run cases.
