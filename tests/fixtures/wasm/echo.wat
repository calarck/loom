;; Minimal WASI echo guest for Loom's WebAssembly plugin host test.
;; Reads stdin into memory and writes the same bytes back to stdout.
(module
  (import "wasi_snapshot_preview1" "fd_read"
    (func $fd_read (param i32 i32 i32 i32) (result i32)))
  (import "wasi_snapshot_preview1" "fd_write"
    (func $fd_write (param i32 i32 i32 i32) (result i32)))

  (memory (export "memory") 1)

  ;; read iovec at 0: buffer=1024, length=4096
  (data (i32.const 0) "\00\04\00\00\00\10\00\00")
  ;; write iovec at 16: buffer=1024, length is written at runtime
  (data (i32.const 16) "\00\04\00\00")

  (func (export "_start")
    ;; fd_read(0, iov=0, iovs_len=1, nread=8)
    (drop (call $fd_read (i32.const 0) (i32.const 0) (i32.const 1) (i32.const 8)))
    ;; write iovec length = nread
    (i32.store (i32.const 20) (i32.load (i32.const 8)))
    ;; fd_write(1, iov=16, iovs_len=1, nwritten=24)
    (drop (call $fd_write (i32.const 1) (i32.const 16) (i32.const 1) (i32.const 24))))
)
