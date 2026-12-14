#include "xcmd_vfs_redirect.h"

#ifdef XCMD_USE_VFS

#include "xcmd_io.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_io.h"
#include "xcmd_ext.h"
#include "xcmd_session.h"
#include <string.h>

typedef struct {
    xcmd_session_t *sess;
    xcmd_vfs_t *vfs;
    xcmd_io_t io;
} vfs_redirect_ctx_t;

/* One context per bound session so simultaneous/multi-session shells do not
 * share redirect state. Nested redirection within a session is rejected. */
static vfs_redirect_ctx_t vfs_ctx_pool[XCMD_VFS_MAX_SESSIONS];

static vfs_redirect_ctx_t *redirect_ctx_find(xcmd_session_t *sess) {
    for (int i = 0; i < XCMD_VFS_MAX_SESSIONS; i++) {
        if (vfs_ctx_pool[i].sess == sess) {
            return &vfs_ctx_pool[i];
        }
    }
    return NULL;
}

static int redirect_abort(xcmd_evt_t *evt) {
    evt->handled = 1;
    if (evt->data.pre_exec.new_argc) {
        *evt->data.pre_exec.new_argc = 0;
    }
    return -1;
}

static int vfs_ext_handler(xcmd_evt_t *evt) {
    vfs_redirect_ctx_t *ctx;
    xcmd_session_t *session;
    char **argv;
    int argc;
    int redirect_idx = -1;
    int append = 0;
    const char *filename;
    uint8_t mode;
    xcmd_vfs_file_t *file;
    int new_argc;

    if (!evt || evt->type != XCMD_EVT_PRE_EXEC) {
        return 0;
    }

    ctx = (vfs_redirect_ctx_t *)evt->user_data;
    if (!ctx || !ctx->vfs) {
        return 0;
    }

    session = evt->session;
    argc = evt->data.pre_exec.argc;
    argv = evt->data.pre_exec.argv;
    if (!argv || argc <= 0) {
        return 0;
    }

    for (int i = 0; i < argc; i++) {
        if (!argv[i]) continue;
        if (strcmp(argv[i], ">") == 0) {
            redirect_idx = i;
            append = 0;
            break;
        }
        if (strcmp(argv[i], ">>") == 0) {
            redirect_idx = i;
            append = 1;
            break;
        }
    }

    if (redirect_idx < 0) {
        return 0;
    }

    if (redirect_idx >= argc - 1 || !argv[redirect_idx + 1] ||
        argv[redirect_idx + 1][0] == '\0') {
        if (session) {
            xcmd_session_print(session, "redirect: missing output file\r\n");
        }
        return redirect_abort(evt);
    }

    if (!session) {
        return redirect_abort(evt);
    }

    if (session->saved_stdout) {
        xcmd_session_print(session,
                           "redirect: nested redirection is not supported\r\n");
        return redirect_abort(evt);
    }

    filename = argv[redirect_idx + 1];
    mode = XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE;
    mode |= append ? XCMD_VFS_MODE_APPEND : XCMD_VFS_MODE_TRUNCATE;

    file = xcmd_vfs_open(ctx->vfs, filename, mode);
    if (!file) {
        xcmd_session_print(session, "redirect: cannot open '%s'\r\n",
                           filename);
        return redirect_abort(evt);
    }

    if (xcmd_vfs_io_init(&ctx->io, file) != 0) {
        xcmd_vfs_close(file);
        xcmd_session_print(session, "redirect: cannot initialize IO\r\n");
        return redirect_abort(evt);
    }

    session->saved_stdout = session->stdout_io;
    session->stdout_io = &ctx->io;

    new_argc = argc - 2;
    for (int i = redirect_idx; i < new_argc; i++) {
        argv[i] = argv[i + 2];
    }
    argv[new_argc] = NULL;
    if (evt->data.pre_exec.new_argc) {
        *evt->data.pre_exec.new_argc = new_argc;
    }

    return 0;
}

static int redirect_hook_registered(xcmd_session_t *sess,
                                    vfs_redirect_ctx_t *ctx) {
    for (uint8_t i = 0; i < sess->ext_count; i++) {
        if (sess->ext[i].handler == vfs_ext_handler &&
            sess->ext[i].user_data == ctx) {
            return 1;
        }
    }
    return 0;
}

void vfs_redirect_init(xcmd_session_t *sess, xcmd_vfs_t *vfs) {
    vfs_redirect_ctx_t *ctx;

    if (!sess || !vfs) {
        return;
    }

    ctx = redirect_ctx_find(sess);
    if (ctx) {
        ctx->vfs = vfs;
        if (!redirect_hook_registered(sess, ctx)) {
            (void)xcmd_ext_register(sess, vfs_ext_handler, ctx);
        }
        return;
    }

    for (int i = 0; i < XCMD_VFS_MAX_SESSIONS; i++) {
        if (!vfs_ctx_pool[i].sess) {
            ctx = &vfs_ctx_pool[i];
            memset(ctx, 0, sizeof(*ctx));
            ctx->sess = sess;
            ctx->vfs = vfs;
            if (xcmd_ext_register(sess, vfs_ext_handler, ctx) != 0) {
                memset(ctx, 0, sizeof(*ctx));
            }
            return;
        }
    }
}

int xcmd_vfs_redirect_open(xcmd_vfs_t *vfs, const char *target, xcmd_io_t *io) {
    xcmd_vfs_file_t *file;

    if (!vfs || !target || !io) return -1;

    file = xcmd_vfs_open(vfs, target,
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                         XCMD_VFS_MODE_TRUNCATE);
    if (!file) {
        return -1;
    }
    if (xcmd_vfs_io_init(io, file) != 0) {
        xcmd_vfs_close(file);
        return -1;
    }
    return 0;
}

int xcmd_vfs_redirect_close(xcmd_io_t *io) {
    if (!io) return -1;
    return xcmd_io_close(io);
}

#endif /* XCMD_USE_VFS */
