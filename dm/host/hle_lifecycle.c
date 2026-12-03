// 宿主生命周期：优雅退出（SIGTERM；iOS 由 App 终止回调调 dm_host_shutdown）。
// 停后台线程（启动块预取）、暂停音频、图形挂起（等在途 NVN 调用结束并清空 GPU 工作），再 _exit(0)；1.5 秒兜底直接 _exit(0)。
// 缺省动作同样约 0.08 秒退出（退出码 143）；本函数的价值是有序停后台线程、退出码 0、给 iOS 生命周期回调一个入口。
// Host lifecycle: graceful exit (SIGTERM; on iOS the App termination callback calls dm_host_shutdown).
// Stop background threads (boot block prefetch), pause audio, suspend graphics (wait for in-flight NVN calls to end and drain GPU work), then _exit(0); a 1.5 s fallback goes straight to _exit(0).
// The default action also exits in about 0.08 s (exit code 143); the value of this function is stopping background threads in order, exit code 0, and giving the iOS lifecycle callback an entry.
#include "hle.h"
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#else
#include <semaphore.h>
#endif
#include <stdatomic.h>
#include <signal.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
void tact_prefetch_stop(void);
void granny_prof_dump(void);
void hlecount_flush(void);
#ifndef __APPLE__
// 没有 GCD：兜底计时与 SIGTERM 收尾各用一条普通线程（信号处理里只 sem_post，异步信号安全）
// No GCD: the fallback timer and the SIGTERM wrap-up each use an ordinary thread (the signal handler only does sem_post, which is async-signal-safe)
static void *shutdown_fallback(void *arg) { (void)arg; usleep(1500 * 1000); LOG("【红】优雅退出 1.5 秒未完成，直接退出"); _exit(0); }
static sem_t g_term_sem;
static void on_term(int sig) { (void)sig; sem_post(&g_term_sem); }
static void *term_main(void *arg) { (void)arg; while (sem_wait(&g_term_sem)) {} dm_host_shutdown("SIGTERM"); return NULL; }
#endif
#ifdef __linux__
static void on_late_fault(int sig) { (void)sig; _exit(0); }
#endif
void dm_host_shutdown(const char *why) {
    static _Atomic int once; if (atomic_exchange(&once, 1)) return;
    uint64_t t0 = now_ns(); LOG("收到 %s：优雅退出", why);
#ifdef __linux__
    // 退出途中不再写核心转储、也不把迟到的 SIGBUS 当崩溃：Steam 关游戏时把 SIGTERM 同时发给 AppImage 的运行时，它一退就卸下挂载，
    // 我们还在收尾的线程一碰映射的文件就 SIGBUS（实测：核心转储 + 退出变慢）。此时进程本来就要结束，直接 _exit(0)。
    // While exiting: no core dump, and a late SIGBUS is not a crash. Steam sends SIGTERM to the AppImage runtime at the same time;
    // it unmounts as it leaves and our wrapping-up threads get SIGBUS on mapped files (seen: core dump + slower exit). The process is ending anyway: _exit(0).
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    { struct sigaction q = {.sa_handler = on_late_fault, .sa_flags = SA_ONSTACK}; sigaction(SIGBUS, &q, NULL); }   // SIGSEGV no: el puerto lo usa para la protección de escritura de texturas
#endif
#ifdef __APPLE__
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 1500 * NSEC_PER_MSEC), dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^{
        LOG("【红】优雅退出 1.5 秒未完成，直接退出"); _exit(0); });
#else
    { pthread_t th; if (!pthread_create(&th, NULL, shutdown_fallback, NULL)) pthread_detach(th); }
#endif
    tact_prefetch_stop();
    granny_prof_dump();
    hlecount_flush();                               // DM_HLECOUNT：_exit 不走 atexit，这里写一份 | DM_HLECOUNT: _exit does not run atexit, write a copy here
    dm_audio_suspend(1);
    dm_gfx_suspend(1);
    LOG("优雅退出完成（%.3f 秒）", (now_ns() - t0) / 1e9);
    _exit(0);
}
void dm_term_install(void) {
#ifndef __APPLE__
    sem_init(&g_term_sem, 0, 0);
    struct sigaction sa = {.sa_handler = on_term, .sa_flags = SA_ONSTACK | SA_RESTART}; sigaction(SIGTERM, &sa, NULL);
    pthread_t th; if (!pthread_create(&th, NULL, term_main, NULL)) pthread_detach(th);
#else
    signal(SIGTERM, SIG_IGN);                       // 不走缺省动作：交给 GCD 信号源在普通线程上收尾 | do not take the default action: hand over to the GCD signal source to wrap up on an ordinary thread
    static dispatch_source_t src;
    src = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0));
    dispatch_source_set_event_handler(src, ^{ dm_host_shutdown("SIGTERM"); });
    dispatch_resume(src);
#endif
}
