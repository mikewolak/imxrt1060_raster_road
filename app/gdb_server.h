/*
 * GDB Remote Server for i.MX RT1060
 * Implements GDB Remote Serial Protocol over TCP
 * Enables remote debugging via Debug Monitor mode
 */

#ifndef GDB_SERVER_H
#define GDB_SERVER_H

#include <stdint.h>
#include <stdbool.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* GDB server TCP port (not 3333 which LinkServer uses) */
#define GDB_SERVER_PORT         2159

/* Maximum packet size (must hold all registers + overhead) */
#define GDB_PACKET_SIZE         1024

/* Cortex-M7 has 8 hardware breakpoints */
#define GDB_MAX_HW_BREAKPOINTS  8

/* Cortex-M7 has 4 hardware watchpoints */
#define GDB_MAX_HW_WATCHPOINTS  4

/* Stop reasons */
typedef enum {
    GDB_STOP_NONE = 0,
    GDB_STOP_BREAKPOINT,
    GDB_STOP_WATCHPOINT,
    GDB_STOP_STEP,
    GDB_STOP_SIGNAL,
    GDB_STOP_HALTED
} gdb_stop_reason_t;

/* Watchpoint types */
typedef enum {
    GDB_WATCH_WRITE = 1,
    GDB_WATCH_READ = 2,
    GDB_WATCH_ACCESS = 3
} gdb_watch_type_t;

/*******************************************************************************
 * API
 ******************************************************************************/

/**
 * Initialize the GDB server
 * Sets up Debug Monitor mode and TCP listener
 * @return true on success
 */
bool GdbServer_Init(void);

/**
 * GDB server task - call from main loop
 * Handles TCP communication and debug events
 */
void GdbServer_Task(void);

/**
 * Check if GDB client is connected
 * @return true if connected
 */
bool GdbServer_IsConnected(void);

/**
 * Signal that target has stopped (called from exception handler)
 * @param reason Why the target stopped
 * @param addr Address that caused the stop (for breakpoint/watchpoint)
 */
void GdbServer_SignalStop(gdb_stop_reason_t reason, uint32_t addr);

/**
 * Get the exception frame for register access
 * @return Pointer to stacked exception frame
 */
uint32_t* GdbServer_GetExceptionFrame(void);

/**
 * Set the exception frame pointer (called from exception handler)
 * @param frame Pointer to stacked exception frame
 */
void GdbServer_SetExceptionFrame(uint32_t *frame);

#endif /* GDB_SERVER_H */
