/*
 * NwOS Python port integration header
 *
 * This header is documentation first: it describes the contract between the
 * NwOS native loader/shell and the Python runtime. The runtime is compiled as
 * a static ELF64 program and installed as /bin/python; it is not linked into
 * the kernel.
 */
#ifndef NWOS_PYTHON_PORT_H
#define NWOS_PYTHON_PORT_H

#define NWOS_PY_VERSION "3.12.0 (NwOS port)"

#define NWOS_PY_ARENA_DEFAULT (8u * 1024u * 1024u)
#define NWOS_PY_ARENA_MIN     (512u * 1024u)

#define NWOS_PY_SOURCE_MAX (256u * 1024u)
#define NWOS_PY_FILE_MAX   (256u * 1024u)
#define NWOS_PY_LINE_MAX   2048

#define NWOS_PY_MAX_PARAMS 16
#define NWOS_PY_MAX_NAMES  16
#define NWOS_PY_MAX_ARGS   32
#define NWOS_PY_MAX_DEPTH  64

/*
 * Shell-facing entry points.
 *
 * python_command(args) is the kernel-side wrapper in
 * sys/kernel/shell/python_command.c. It locates the installed /bin/python
 * payload and runs it with the forwarded arguments.
 *
 * cmd_run(args) runs any installed .nwo package or native EXEC payload.
 */
void python_command(const char* args);
void cmd_run(const char* args);

#endif /* NWOS_PYTHON_PORT_H */
