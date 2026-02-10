/*
 * GDB Remote Server for i.MX RT1060
 * Implements GDB Remote Serial Protocol over TCP
 * Uses Cortex-M7 Debug Monitor mode for self-debugging
 */

#include "gdb_server.h"
#include "fsl_debug_console.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include <string.h>
#include <stdio.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Cortex-M7 Debug Registers (directly accessible in monitor mode) */
#define DEMCR           (*(volatile uint32_t*)0xE000EDFC)  /* Debug Exception Monitor Control */
#define DFSR            (*(volatile uint32_t*)0xE000ED30)  /* Debug Fault Status Register */

/* Debug Exception Monitor Control Register bits */
#define DEMCR_TRCENA    (1UL << 24)  /* Enable DWT and ITM */
#define DEMCR_MON_EN    (1UL << 16)  /* Enable Debug Monitor exception */
#define DEMCR_MON_PEND  (1UL << 17)  /* Pend Debug Monitor exception */
#define DEMCR_MON_STEP  (1UL << 18)  /* Step the processor */

/* Debug Fault Status Register bits */
#define DFSR_HALTED     (1UL << 0)   /* Halt requested */
#define DFSR_BKPT       (1UL << 1)   /* Breakpoint */
#define DFSR_DWTTRAP    (1UL << 2)   /* DWT match */
#define DFSR_VCATCH     (1UL << 3)   /* Vector catch */
#define DFSR_EXTERNAL   (1UL << 4)   /* External debug request */

/* Flash Patch and Breakpoint Unit */
#define FP_CTRL         (*(volatile uint32_t*)0xE0002000)  /* FPB Control */
#define FP_REMAP        (*(volatile uint32_t*)0xE0002004)  /* FPB Remap */
#define FP_COMP(n)      (*(volatile uint32_t*)(0xE0002008 + (n)*4))  /* Comparators */

#define FP_CTRL_ENABLE  (1UL << 0)   /* Enable FPB */
#define FP_CTRL_KEY     (1UL << 1)   /* Write key (must be 1 to write) */

/* Data Watchpoint and Trace Unit */
#define DWT_CTRL        (*(volatile uint32_t*)0xE0001000)  /* DWT Control */
#define DWT_COMP(n)     (*(volatile uint32_t*)(0xE0001020 + (n)*16))  /* Comparator value */
#define DWT_MASK(n)     (*(volatile uint32_t*)(0xE0001024 + (n)*16))  /* Comparator mask */
#define DWT_FUNC(n)     (*(volatile uint32_t*)(0xE0001028 + (n)*16))  /* Comparator function */

/* DWT function register bits */
#define DWT_FUNC_DISABLED   0
#define DWT_FUNC_WATCHR     5   /* Watchpoint on read */
#define DWT_FUNC_WATCHW     6   /* Watchpoint on write */
#define DWT_FUNC_WATCHRW    7   /* Watchpoint on read or write */

/* Exception frame offsets (basic frame, no FPU) */
#define EXC_FRAME_R0    0
#define EXC_FRAME_R1    1
#define EXC_FRAME_R2    2
#define EXC_FRAME_R3    3
#define EXC_FRAME_R12   4
#define EXC_FRAME_LR    5
#define EXC_FRAME_PC    6
#define EXC_FRAME_XPSR  7

/* GDB signal numbers */
#define GDB_SIGTRAP     5   /* Trace/breakpoint trap */
#define GDB_SIGINT      2   /* Interrupt */

/*******************************************************************************
 * Types
 ******************************************************************************/

/* Hardware breakpoint state */
typedef struct {
    bool enabled;
    uint32_t addr;
} hw_breakpoint_t;

/* Hardware watchpoint state */
typedef struct {
    bool enabled;
    uint32_t addr;
    uint32_t size;
    gdb_watch_type_t type;
} hw_watchpoint_t;

/* GDB server state */
typedef struct {
    struct tcp_pcb *listen_pcb;
    struct tcp_pcb *client_pcb;

    /* Receive buffer */
    char rx_buf[GDB_PACKET_SIZE];
    uint16_t rx_len;

    /* Transmit buffer */
    char tx_buf[GDB_PACKET_SIZE];

    /* Target state */
    bool target_halted;
    gdb_stop_reason_t stop_reason;
    uint32_t stop_addr;
    uint32_t *exc_frame;    /* Pointer to exception frame on stack */
    uint32_t saved_regs[16]; /* R0-R15 saved state */
    uint32_t saved_xpsr;

    /* Stepping state */
    bool single_stepping;

    /* Hardware breakpoints */
    hw_breakpoint_t breakpoints[GDB_MAX_HW_BREAKPOINTS];

    /* Hardware watchpoints */
    hw_watchpoint_t watchpoints[GDB_MAX_HW_WATCHPOINTS];

    /* Initialization state */
    bool initialized;
} gdb_server_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

static gdb_server_t s_gdb;

/* Hex conversion table */
static const char s_hex_chars[] = "0123456789abcdef";

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static void gdb_init_debug_hardware(void);
static err_t gdb_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t gdb_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void gdb_err(void *arg, err_t err);
static void gdb_close_client(void);

static void gdb_process_packet(const char *packet, uint16_t len);
static void gdb_send_packet(const char *data);
static void gdb_send_empty(void);
static void gdb_send_ok(void);
static void gdb_send_error(uint8_t err);
static void gdb_send_stop_reply(void);

static uint8_t gdb_checksum(const char *data, uint16_t len);
static int gdb_hex_to_int(char c);
static uint32_t gdb_hex_to_u32(const char *hex, int digits);
static void gdb_u32_to_hex(uint32_t val, char *hex);
static void gdb_u8_to_hex(uint8_t val, char *hex);
static void gdb_mem_to_hex(const uint8_t *mem, char *hex, uint32_t len);
static void gdb_hex_to_mem(const char *hex, uint8_t *mem, uint32_t len);

static void gdb_handle_query(const char *packet);
static void gdb_handle_read_registers(void);
static void gdb_handle_write_registers(const char *packet);
static void gdb_handle_read_memory(const char *packet);
static void gdb_handle_write_memory(const char *packet);
static void gdb_handle_continue(const char *packet);
static void gdb_handle_step(const char *packet);
static void gdb_handle_breakpoint(const char *packet, bool set);
static void gdb_handle_kill(void);

static bool gdb_set_hw_breakpoint(uint32_t addr);
static bool gdb_clear_hw_breakpoint(uint32_t addr);
static bool gdb_set_hw_watchpoint(uint32_t addr, uint32_t size, gdb_watch_type_t type);
static bool gdb_clear_hw_watchpoint(uint32_t addr);

static uint32_t gdb_read_register(int reg);
static void gdb_write_register(int reg, uint32_t val);

/*******************************************************************************
 * Code
 ******************************************************************************/

/**
 * Initialize debug hardware for monitor mode
 */
static void gdb_init_debug_hardware(void)
{
    /* Enable DWT and ITM */
    DEMCR |= DEMCR_TRCENA;

    /* Enable Debug Monitor exception */
    DEMCR |= DEMCR_MON_EN;

    /* Enable FPB (Flash Patch and Breakpoint unit) */
    FP_CTRL = FP_CTRL_KEY | FP_CTRL_ENABLE;

    /* Clear all breakpoint comparators */
    for (int i = 0; i < GDB_MAX_HW_BREAKPOINTS; i++) {
        FP_COMP(i) = 0;
        s_gdb.breakpoints[i].enabled = false;
    }

    /* Clear all watchpoint comparators */
    for (int i = 0; i < GDB_MAX_HW_WATCHPOINTS; i++) {
        DWT_FUNC(i) = DWT_FUNC_DISABLED;
        s_gdb.watchpoints[i].enabled = false;
    }

    /* Clear any pending debug faults */
    DFSR = DFSR_HALTED | DFSR_BKPT | DFSR_DWTTRAP | DFSR_VCATCH | DFSR_EXTERNAL;

    PRINTF("GDB: Debug hardware initialized (FPB + DWT)\r\n");
}

/**
 * Calculate GDB packet checksum
 */
static uint8_t gdb_checksum(const char *data, uint16_t len)
{
    uint8_t sum = 0;
    for (uint16_t i = 0; i < len; i++) {
        sum += data[i];
    }
    return sum;
}

/**
 * Convert hex character to integer
 */
static int gdb_hex_to_int(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/**
 * Convert hex string to u32
 */
static uint32_t gdb_hex_to_u32(const char *hex, int digits)
{
    uint32_t val = 0;
    for (int i = 0; i < digits; i++) {
        int n = gdb_hex_to_int(hex[i]);
        if (n < 0) break;
        val = (val << 4) | n;
    }
    return val;
}

/**
 * Convert u32 to hex string (8 chars, little-endian for GDB)
 */
static void gdb_u32_to_hex(uint32_t val, char *hex)
{
    /* GDB expects little-endian byte order */
    for (int i = 0; i < 4; i++) {
        uint8_t byte = (val >> (i * 8)) & 0xFF;
        hex[i*2] = s_hex_chars[(byte >> 4) & 0xF];
        hex[i*2+1] = s_hex_chars[byte & 0xF];
    }
}

/**
 * Convert u8 to hex string (2 chars)
 */
static void gdb_u8_to_hex(uint8_t val, char *hex)
{
    hex[0] = s_hex_chars[(val >> 4) & 0xF];
    hex[1] = s_hex_chars[val & 0xF];
}

/**
 * Convert memory to hex string
 */
static void gdb_mem_to_hex(const uint8_t *mem, char *hex, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        gdb_u8_to_hex(mem[i], &hex[i*2]);
    }
    hex[len*2] = '\0';
}

/**
 * Convert hex string to memory
 */
static void gdb_hex_to_mem(const char *hex, uint8_t *mem, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        int hi = gdb_hex_to_int(hex[i*2]);
        int lo = gdb_hex_to_int(hex[i*2+1]);
        if (hi < 0 || lo < 0) break;
        mem[i] = (hi << 4) | lo;
    }
}

/**
 * Send GDB packet with checksum
 */
static void gdb_send_packet(const char *data)
{
    if (s_gdb.client_pcb == NULL) return;

    uint16_t len = strlen(data);
    uint8_t sum = gdb_checksum(data, len);

    /* Format: $<data>#<checksum> */
    char *p = s_gdb.tx_buf;
    *p++ = '$';
    memcpy(p, data, len);
    p += len;
    *p++ = '#';
    gdb_u8_to_hex(sum, p);
    p += 2;

    tcp_write(s_gdb.client_pcb, s_gdb.tx_buf, p - s_gdb.tx_buf, TCP_WRITE_FLAG_COPY);
    tcp_output(s_gdb.client_pcb);
}

/**
 * Send empty response (unsupported command)
 */
static void gdb_send_empty(void)
{
    gdb_send_packet("");
}

/**
 * Send OK response
 */
static void gdb_send_ok(void)
{
    gdb_send_packet("OK");
}

/**
 * Send error response
 */
static void gdb_send_error(uint8_t err)
{
    char buf[4];
    buf[0] = 'E';
    gdb_u8_to_hex(err, &buf[1]);
    buf[3] = '\0';
    gdb_send_packet(buf);
}

/**
 * Send stop reply (T packet with signal and optional info)
 */
static void gdb_send_stop_reply(void)
{
    char buf[64];
    int signal = GDB_SIGTRAP;

    snprintf(buf, sizeof(buf), "T%02xthread:01;", signal);
    gdb_send_packet(buf);
}

/**
 * Read a CPU register
 * Registers 0-12: R0-R12
 * Register 13: SP
 * Register 14: LR
 * Register 15: PC
 * Register 16-24: FPU (not implemented)
 * Register 25: CPSR (XPSR)
 */
static uint32_t gdb_read_register(int reg)
{
    if (s_gdb.exc_frame == NULL) {
        return s_gdb.saved_regs[reg < 16 ? reg : 0];
    }

    switch (reg) {
        case 0:  return s_gdb.exc_frame[EXC_FRAME_R0];
        case 1:  return s_gdb.exc_frame[EXC_FRAME_R1];
        case 2:  return s_gdb.exc_frame[EXC_FRAME_R2];
        case 3:  return s_gdb.exc_frame[EXC_FRAME_R3];
        case 4:  /* R4 - not on exception frame, need saved value */
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
            return s_gdb.saved_regs[reg];
        case 12: return s_gdb.exc_frame[EXC_FRAME_R12];
        case 13: /* SP - calculate from exception frame pointer */
            return (uint32_t)s_gdb.exc_frame + 32; /* 8 words on stack */
        case 14: return s_gdb.exc_frame[EXC_FRAME_LR];
        case 15: return s_gdb.exc_frame[EXC_FRAME_PC];
        case 25: return s_gdb.exc_frame[EXC_FRAME_XPSR];
        default: return 0;
    }
}

/**
 * Write a CPU register
 */
static void gdb_write_register(int reg, uint32_t val)
{
    if (s_gdb.exc_frame == NULL) {
        if (reg < 16) s_gdb.saved_regs[reg] = val;
        return;
    }

    switch (reg) {
        case 0:  s_gdb.exc_frame[EXC_FRAME_R0] = val; break;
        case 1:  s_gdb.exc_frame[EXC_FRAME_R1] = val; break;
        case 2:  s_gdb.exc_frame[EXC_FRAME_R2] = val; break;
        case 3:  s_gdb.exc_frame[EXC_FRAME_R3] = val; break;
        case 4:
        case 5:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
        case 11:
            s_gdb.saved_regs[reg] = val; break;
        case 12: s_gdb.exc_frame[EXC_FRAME_R12] = val; break;
        case 14: s_gdb.exc_frame[EXC_FRAME_LR] = val; break;
        case 15: s_gdb.exc_frame[EXC_FRAME_PC] = val; break;
        case 25: s_gdb.exc_frame[EXC_FRAME_XPSR] = val; break;
    }
}

/**
 * Handle 'g' - read all registers
 * For Cortex-M7 with VFPv5, arm-none-eabi-gdb expects:
 * R0-R12, SP, LR, PC (16 regs, 32-bit each)
 * xPSR (1 reg)
 * FPU: D0-D15 (16 regs, 64-bit each = 32 words)
 * FPSCR (1 reg)
 * Total: 17 + 32 + 1 = 50 32-bit words = 400 hex chars
 *
 * But simpler: just provide 26 regs (core + minimal FPU) and tell GDB
 * we don't support extended features.
 */
static void gdb_handle_read_registers(void)
{
    /* Provide enough for basic ARM: 16 core regs + xPSR = 17 regs */
    /* GDB may complain but should work for basic debugging */
    char buf[GDB_PACKET_SIZE];
    char *p = buf;

    /* R0-R15 (16 core registers) */
    for (int i = 0; i < 16; i++) {
        gdb_u32_to_hex(gdb_read_register(i), p);
        p += 8;
    }

    /* xPSR (CPSR equivalent) - this is register 25 in our internal numbering */
    gdb_u32_to_hex(gdb_read_register(25), p);
    p += 8;

    /* FPU registers D0-D15 as 32 x 32-bit words (all zeros for now) */
    for (int i = 0; i < 32; i++) {
        gdb_u32_to_hex(0, p);
        p += 8;
    }

    /* FPSCR */
    gdb_u32_to_hex(0, p);
    p += 8;

    *p = '\0';
    gdb_send_packet(buf);
}

/**
 * Handle 'G' - write all registers
 */
static void gdb_handle_write_registers(const char *packet)
{
    const char *hex = packet + 1; /* Skip 'G' */

    /* R0-R15 */
    for (int i = 0; i < 16; i++) {
        /* Parse little-endian hex */
        uint32_t val = 0;
        for (int j = 0; j < 4; j++) {
            int hi = gdb_hex_to_int(hex[j*2]);
            int lo = gdb_hex_to_int(hex[j*2+1]);
            if (hi >= 0 && lo >= 0) {
                val |= ((hi << 4) | lo) << (j * 8);
            }
        }
        gdb_write_register(i, val);
        hex += 8;
    }

    gdb_send_ok();
}

/**
 * Handle 'm' - read memory
 * Format: m<addr>,<length>
 */
static void gdb_handle_read_memory(const char *packet)
{
    const char *p = packet + 1;

    /* Parse address */
    uint32_t addr = 0;
    while (*p && *p != ',') {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        addr = (addr << 4) | n;
    }

    if (*p++ != ',') {
        gdb_send_error(1);
        return;
    }

    /* Parse length */
    uint32_t len = 0;
    while (*p) {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        len = (len << 4) | n;
    }

    /* Limit length to buffer size */
    if (len > (GDB_PACKET_SIZE - 8) / 2) {
        len = (GDB_PACKET_SIZE - 8) / 2;
    }

    /* Read memory and convert to hex */
    char buf[GDB_PACKET_SIZE];
    gdb_mem_to_hex((uint8_t*)addr, buf, len);
    gdb_send_packet(buf);
}

/**
 * Handle 'M' - write memory
 * Format: M<addr>,<length>:<data>
 */
static void gdb_handle_write_memory(const char *packet)
{
    const char *p = packet + 1;

    /* Parse address */
    uint32_t addr = 0;
    while (*p && *p != ',') {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        addr = (addr << 4) | n;
    }

    if (*p++ != ',') {
        gdb_send_error(1);
        return;
    }

    /* Parse length */
    uint32_t len = 0;
    while (*p && *p != ':') {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        len = (len << 4) | n;
    }

    if (*p++ != ':') {
        gdb_send_error(2);
        return;
    }

    /* Write memory */
    gdb_hex_to_mem(p, (uint8_t*)addr, len);
    gdb_send_ok();
}

/**
 * Set a hardware breakpoint using FPB
 */
static bool gdb_set_hw_breakpoint(uint32_t addr)
{
    /* FPB requires address to be in code region and aligned */
    /* For Thumb, bit 0 of address indicates Thumb mode but isn't the actual address */
    addr &= ~1;  /* Clear Thumb bit */

    /* Find free breakpoint slot */
    for (int i = 0; i < GDB_MAX_HW_BREAKPOINTS; i++) {
        if (!s_gdb.breakpoints[i].enabled) {
            /* FP_COMPn format:
             * [0] = ENABLE
             * [1:2] = REPLACE (00 = remap, 01 = BKPT low halfword, 10 = BKPT high halfword, 11 = BKPT both)
             * [4:28] = COMP (address bits [28:2])
             */
            uint32_t comp = (addr & 0x1FFFFFFC) | (3 << 0);  /* Enable + match both halfwords */
            FP_COMP(i) = comp;

            s_gdb.breakpoints[i].enabled = true;
            s_gdb.breakpoints[i].addr = addr;

            PRINTF("GDB: Set breakpoint %d at 0x%08lx\r\n", i, addr);
            return true;
        }
    }

    PRINTF("GDB: No free breakpoint slots\r\n");
    return false;
}

/**
 * Clear a hardware breakpoint
 */
static bool gdb_clear_hw_breakpoint(uint32_t addr)
{
    addr &= ~1;  /* Clear Thumb bit */

    for (int i = 0; i < GDB_MAX_HW_BREAKPOINTS; i++) {
        if (s_gdb.breakpoints[i].enabled && s_gdb.breakpoints[i].addr == addr) {
            FP_COMP(i) = 0;
            s_gdb.breakpoints[i].enabled = false;

            PRINTF("GDB: Cleared breakpoint %d at 0x%08lx\r\n", i, addr);
            return true;
        }
    }

    return false;
}

/**
 * Set a hardware watchpoint using DWT
 */
static bool gdb_set_hw_watchpoint(uint32_t addr, uint32_t size, gdb_watch_type_t type)
{
    /* Find free watchpoint slot */
    for (int i = 0; i < GDB_MAX_HW_WATCHPOINTS; i++) {
        if (!s_gdb.watchpoints[i].enabled) {
            /* Calculate mask for size (must be power of 2) */
            uint32_t mask = 0;
            uint32_t s = size;
            while (s > 1) {
                mask++;
                s >>= 1;
            }

            /* Set comparator and function */
            DWT_COMP(i) = addr;
            DWT_MASK(i) = mask;

            uint32_t func;
            switch (type) {
                case GDB_WATCH_WRITE:  func = DWT_FUNC_WATCHW; break;
                case GDB_WATCH_READ:   func = DWT_FUNC_WATCHR; break;
                case GDB_WATCH_ACCESS: func = DWT_FUNC_WATCHRW; break;
                default: func = DWT_FUNC_WATCHRW; break;
            }
            DWT_FUNC(i) = func;

            s_gdb.watchpoints[i].enabled = true;
            s_gdb.watchpoints[i].addr = addr;
            s_gdb.watchpoints[i].size = size;
            s_gdb.watchpoints[i].type = type;

            PRINTF("GDB: Set watchpoint %d at 0x%08lx size %lu\r\n", i, addr, size);
            return true;
        }
    }

    PRINTF("GDB: No free watchpoint slots\r\n");
    return false;
}

/**
 * Clear a hardware watchpoint
 */
static bool gdb_clear_hw_watchpoint(uint32_t addr)
{
    for (int i = 0; i < GDB_MAX_HW_WATCHPOINTS; i++) {
        if (s_gdb.watchpoints[i].enabled && s_gdb.watchpoints[i].addr == addr) {
            DWT_FUNC(i) = DWT_FUNC_DISABLED;
            s_gdb.watchpoints[i].enabled = false;

            PRINTF("GDB: Cleared watchpoint %d at 0x%08lx\r\n", i, addr);
            return true;
        }
    }

    return false;
}

/**
 * Handle 'c' - continue execution
 */
static void gdb_handle_continue(const char *packet)
{
    (void)packet;

    /* Clear stepping mode */
    s_gdb.single_stepping = false;
    DEMCR &= ~DEMCR_MON_STEP;

    /* Clear debug fault status */
    DFSR = DFSR_HALTED | DFSR_BKPT | DFSR_DWTTRAP | DFSR_VCATCH | DFSR_EXTERNAL;

    /* Resume execution */
    s_gdb.target_halted = false;

    PRINTF("GDB: Continue\r\n");
}

/**
 * Handle 's' - single step
 */
static void gdb_handle_step(const char *packet)
{
    (void)packet;

    /* Enable stepping mode */
    s_gdb.single_stepping = true;
    DEMCR |= DEMCR_MON_STEP;

    /* Clear debug fault status */
    DFSR = DFSR_HALTED | DFSR_BKPT | DFSR_DWTTRAP | DFSR_VCATCH | DFSR_EXTERNAL;

    /* Resume for one instruction */
    s_gdb.target_halted = false;

    PRINTF("GDB: Step\r\n");
}

/**
 * Handle 'Z'/'z' - set/clear breakpoint or watchpoint
 * Format: Z<type>,<addr>,<kind>
 * type: 0=sw bp, 1=hw bp, 2=write wp, 3=read wp, 4=access wp
 */
static void gdb_handle_breakpoint(const char *packet, bool set)
{
    int type = gdb_hex_to_int(packet[1]);
    if (type < 0 || packet[2] != ',') {
        gdb_send_error(1);
        return;
    }

    const char *p = packet + 3;

    /* Parse address */
    uint32_t addr = 0;
    while (*p && *p != ',') {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        addr = (addr << 4) | n;
    }

    if (*p++ != ',') {
        gdb_send_error(2);
        return;
    }

    /* Parse kind/size */
    uint32_t kind = 0;
    while (*p) {
        int n = gdb_hex_to_int(*p++);
        if (n < 0) break;
        kind = (kind << 4) | n;
    }

    bool ok = false;

    switch (type) {
        case 0: /* Software breakpoint - treat as hardware */
        case 1: /* Hardware breakpoint */
            if (set) {
                ok = gdb_set_hw_breakpoint(addr);
            } else {
                ok = gdb_clear_hw_breakpoint(addr);
            }
            break;

        case 2: /* Write watchpoint */
            if (set) {
                ok = gdb_set_hw_watchpoint(addr, kind, GDB_WATCH_WRITE);
            } else {
                ok = gdb_clear_hw_watchpoint(addr);
            }
            break;

        case 3: /* Read watchpoint */
            if (set) {
                ok = gdb_set_hw_watchpoint(addr, kind, GDB_WATCH_READ);
            } else {
                ok = gdb_clear_hw_watchpoint(addr);
            }
            break;

        case 4: /* Access watchpoint */
            if (set) {
                ok = gdb_set_hw_watchpoint(addr, kind, GDB_WATCH_ACCESS);
            } else {
                ok = gdb_clear_hw_watchpoint(addr);
            }
            break;

        default:
            gdb_send_empty();
            return;
    }

    if (ok) {
        gdb_send_ok();
    } else {
        gdb_send_error(3);
    }
}

/**
 * Handle 'q' - query commands
 */
static void gdb_handle_query(const char *packet)
{
    if (strncmp(packet, "qSupported", 10) == 0) {
        /* Report our capabilities */
        gdb_send_packet("PacketSize=400;hwbreak+;swbreak-");
    }
    else if (strncmp(packet, "qAttached", 9) == 0) {
        /* We're always attached */
        gdb_send_packet("1");
    }
    else if (strncmp(packet, "qC", 2) == 0) {
        /* Current thread */
        gdb_send_packet("QC01");
    }
    else if (strncmp(packet, "qfThreadInfo", 12) == 0) {
        /* First thread info query */
        gdb_send_packet("m01");
    }
    else if (strncmp(packet, "qsThreadInfo", 12) == 0) {
        /* Subsequent thread info query */
        gdb_send_packet("l");
    }
    else if (strncmp(packet, "qOffsets", 8) == 0) {
        /* Section offsets - we run from fixed addresses */
        gdb_send_packet("Text=0;Data=0;Bss=0");
    }
    else {
        gdb_send_empty();
    }
}

/**
 * Handle 'k' - kill
 */
static void gdb_handle_kill(void)
{
    PRINTF("GDB: Kill request - resetting\r\n");
    /* Could trigger system reset here */
    NVIC_SystemReset();
}

/**
 * Process a complete GDB packet
 */
static void gdb_process_packet(const char *packet, uint16_t len)
{
    (void)len;

    /* Send ACK */
    if (s_gdb.client_pcb) {
        tcp_write(s_gdb.client_pcb, "+", 1, TCP_WRITE_FLAG_COPY);
        tcp_output(s_gdb.client_pcb);
    }

    switch (packet[0]) {
        case '?':
            /* Query halt reason */
            gdb_send_stop_reply();
            break;

        case 'g':
            /* Read registers */
            gdb_handle_read_registers();
            break;

        case 'G':
            /* Write registers */
            gdb_handle_write_registers(packet);
            break;

        case 'm':
            /* Read memory */
            gdb_handle_read_memory(packet);
            break;

        case 'M':
            /* Write memory */
            gdb_handle_write_memory(packet);
            break;

        case 'c':
            /* Continue */
            gdb_handle_continue(packet);
            break;

        case 's':
            /* Step */
            gdb_handle_step(packet);
            break;

        case 'Z':
            /* Set breakpoint/watchpoint */
            gdb_handle_breakpoint(packet, true);
            break;

        case 'z':
            /* Clear breakpoint/watchpoint */
            gdb_handle_breakpoint(packet, false);
            break;

        case 'q':
            /* Query */
            gdb_handle_query(packet);
            break;

        case 'H':
            /* Set thread - we only have one */
            gdb_send_ok();
            break;

        case 'k':
            /* Kill */
            gdb_handle_kill();
            break;

        case 'D':
            /* Detach */
            PRINTF("GDB: Detach\r\n");
            gdb_send_ok();
            /* Don't close immediately - let the OK be sent first */
            break;

        case 'v':
            /* v commands - vCont, vMustReplyEmpty, etc. */
            if (strncmp(packet, "vMustReplyEmpty", 15) == 0) {
                gdb_send_empty();
            } else if (strncmp(packet, "vCont?", 6) == 0) {
                /* Report supported vCont actions */
                gdb_send_packet("vCont;c;s");
            } else if (strncmp(packet, "vCont;c", 7) == 0) {
                gdb_handle_continue(packet);
            } else if (strncmp(packet, "vCont;s", 7) == 0) {
                gdb_handle_step(packet);
            } else {
                gdb_send_empty();
            }
            break;

        default:
            /* Unknown command */
            gdb_send_empty();
            break;
    }
}

/**
 * TCP receive callback
 */
static err_t gdb_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (err != ERR_OK || p == NULL) {
        if (p != NULL) pbuf_free(p);
        gdb_close_client();
        return ERR_OK;
    }

    /* Process received data */
    struct pbuf *q = p;
    while (q != NULL) {
        char *data = (char*)q->payload;
        uint16_t len = q->len;

        for (uint16_t i = 0; i < len; i++) {
            char c = data[i];

            if (c == '+' || c == '-') {
                /* ACK/NAK - ignore for now */
                continue;
            }

            if (c == 0x03) {
                /* Ctrl-C - break */
                PRINTF("GDB: Break received\r\n");
                s_gdb.target_halted = true;
                s_gdb.stop_reason = GDB_STOP_SIGNAL;
                gdb_send_stop_reply();
                continue;
            }

            if (c == '$') {
                /* Start of packet */
                s_gdb.rx_len = 0;
                continue;
            }

            if (c == '#') {
                /* End of packet - next 2 chars are checksum */
                /* For now, just process the packet (ignore checksum verification) */
                if (s_gdb.rx_len > 0) {
                    s_gdb.rx_buf[s_gdb.rx_len] = '\0';
                    gdb_process_packet(s_gdb.rx_buf, s_gdb.rx_len);
                }
                s_gdb.rx_len = 0;
                i += 2; /* Skip checksum */
                continue;
            }

            /* Add to buffer */
            if (s_gdb.rx_len < GDB_PACKET_SIZE - 1) {
                s_gdb.rx_buf[s_gdb.rx_len++] = c;
            }
        }

        q = q->next;
    }

    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);

    return ERR_OK;
}

/**
 * TCP error callback
 */
static void gdb_err(void *arg, err_t err)
{
    (void)arg;
    (void)err;

    s_gdb.client_pcb = NULL;
    PRINTF("GDB: Connection error\r\n");
}

/**
 * Close client connection
 */
static void gdb_close_client(void)
{
    if (s_gdb.client_pcb != NULL) {
        tcp_arg(s_gdb.client_pcb, NULL);
        tcp_recv(s_gdb.client_pcb, NULL);
        tcp_err(s_gdb.client_pcb, NULL);
        tcp_close(s_gdb.client_pcb);
        s_gdb.client_pcb = NULL;
        PRINTF("GDB: Client disconnected\r\n");
    }
}

/**
 * TCP accept callback
 */
static err_t gdb_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK || newpcb == NULL) {
        return ERR_VAL;
    }

    /* Only one client at a time */
    if (s_gdb.client_pcb != NULL) {
        tcp_abort(newpcb);
        return ERR_ABRT;
    }

    s_gdb.client_pcb = newpcb;

    tcp_arg(newpcb, NULL);
    tcp_recv(newpcb, gdb_recv);
    tcp_err(newpcb, gdb_err);
    tcp_nagle_disable(newpcb);

    s_gdb.rx_len = 0;

    /* Mark target as halted for initial stop */
    s_gdb.target_halted = true;
    s_gdb.stop_reason = GDB_STOP_SIGNAL;

    PRINTF("GDB: Client connected from %d.%d.%d.%d\r\n",
           ip4_addr1(&newpcb->remote_ip),
           ip4_addr2(&newpcb->remote_ip),
           ip4_addr3(&newpcb->remote_ip),
           ip4_addr4(&newpcb->remote_ip));

    return ERR_OK;
}

/**
 * Initialize GDB server
 */
bool GdbServer_Init(void)
{
    if (s_gdb.initialized) {
        return true;
    }

    memset(&s_gdb, 0, sizeof(s_gdb));

    PRINTF("GDB Server: Initializing...\r\n");

    /* Initialize debug hardware */
    gdb_init_debug_hardware();

    /* Create TCP listener */
    s_gdb.listen_pcb = tcp_new();
    if (s_gdb.listen_pcb == NULL) {
        PRINTF("GDB Server: Failed to create PCB\r\n");
        return false;
    }

    err_t err = tcp_bind(s_gdb.listen_pcb, IP_ADDR_ANY, GDB_SERVER_PORT);
    if (err != ERR_OK) {
        PRINTF("GDB Server: Failed to bind port %d\r\n", GDB_SERVER_PORT);
        tcp_close(s_gdb.listen_pcb);
        s_gdb.listen_pcb = NULL;
        return false;
    }

    struct tcp_pcb *listen_pcb = tcp_listen(s_gdb.listen_pcb);
    if (listen_pcb == NULL) {
        PRINTF("GDB Server: Failed to listen\r\n");
        tcp_close(s_gdb.listen_pcb);
        s_gdb.listen_pcb = NULL;
        return false;
    }
    s_gdb.listen_pcb = listen_pcb;

    tcp_accept(s_gdb.listen_pcb, gdb_accept);

    s_gdb.initialized = true;
    PRINTF("GDB Server: Listening on port %d\r\n", GDB_SERVER_PORT);
    PRINTF("GDB Server: Connect with: arm-none-eabi-gdb -ex \"target remote <ip>:%d\"\r\n",
           GDB_SERVER_PORT);

    return true;
}

/**
 * GDB server task
 */
void GdbServer_Task(void)
{
    /* Nothing to poll - all handled by TCP callbacks */
    /* Debug events are handled by the DebugMon exception */
}

/**
 * Check if GDB client is connected
 */
bool GdbServer_IsConnected(void)
{
    return (s_gdb.client_pcb != NULL);
}

/**
 * Signal stop from exception handler
 */
void GdbServer_SignalStop(gdb_stop_reason_t reason, uint32_t addr)
{
    s_gdb.target_halted = true;
    s_gdb.stop_reason = reason;
    s_gdb.stop_addr = addr;

    if (s_gdb.client_pcb != NULL) {
        gdb_send_stop_reply();
    }
}

/**
 * Get exception frame pointer
 */
uint32_t* GdbServer_GetExceptionFrame(void)
{
    return s_gdb.exc_frame;
}

/**
 * Set exception frame pointer
 */
void GdbServer_SetExceptionFrame(uint32_t *frame)
{
    s_gdb.exc_frame = frame;
}

/*******************************************************************************
 * Debug Monitor Exception Handler
 * This is called when a debug event occurs (breakpoint, watchpoint, step)
 ******************************************************************************/

void DebugMon_Handler(void)
{
    /* Get the exception frame from MSP or PSP */
    uint32_t *frame;
    __asm volatile (
        "TST LR, #4\n"
        "ITE EQ\n"
        "MRSEQ %0, MSP\n"
        "MRSNE %0, PSP\n"
        : "=r" (frame)
    );

    /* Save frame pointer for register access */
    GdbServer_SetExceptionFrame(frame);

    /* Determine stop reason from DFSR */
    uint32_t dfsr = DFSR;
    gdb_stop_reason_t reason = GDB_STOP_SIGNAL;
    uint32_t addr = frame[EXC_FRAME_PC];

    if (dfsr & DFSR_BKPT) {
        reason = GDB_STOP_BREAKPOINT;
    } else if (dfsr & DFSR_DWTTRAP) {
        reason = GDB_STOP_WATCHPOINT;
    } else if (s_gdb.single_stepping) {
        reason = GDB_STOP_STEP;
    }

    /* Clear debug fault status */
    DFSR = dfsr;

    /* Clear stepping mode after step */
    if (s_gdb.single_stepping) {
        DEMCR &= ~DEMCR_MON_STEP;
        s_gdb.single_stepping = false;
    }

    /* Signal stop to GDB */
    GdbServer_SignalStop(reason, addr);

    /* Wait for GDB to tell us to continue */
    /* This is tricky - we need to process network while halted */
    while (s_gdb.target_halted && GdbServer_IsConnected()) {
        /* Process network - this requires the main stack */
        extern void Network_Task(void);
        Network_Task();
    }
}
