/*
 * Firmware Sender - Host tool for sending firmware to i.MX RT1060 over network
 *
 * Supports both raw binary (.bin) and ELF (.elf) files.
 * ELF files are parsed to extract loadable segments and entry point.
 *
 * Usage: fw_send <ip_address> <firmware.bin|.elf> [load_addr]
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

#define FIRMWARE_RECEIVER_PORT  5555
#define FIRMWARE_MAGIC          0x46574152  /* 'FWAR' */
#define RECV_TIMEOUT_SEC        60

/*******************************************************************************
 * Firmware protocol header - must match sd_boot_writer.h
 ******************************************************************************/
typedef struct {
    uint32_t magic;
    uint32_t size;
    uint32_t entry_offset;
    uint32_t crc32;
    uint32_t load_addr;
    uint32_t flags;
    uint32_t reserved[2];
} firmware_header_t;

/*******************************************************************************
 * ELF32 structures (for ARM)
 ******************************************************************************/

#define EI_NIDENT       16
#define ELFMAG          "\177ELF"
#define ELFCLASS32      1
#define ELFDATA2LSB     1       /* Little endian */
#define EM_ARM          40
#define PT_LOAD         1
#define PT_NULL         0

typedef struct {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint32_t e_entry;
    uint32_t e_phoff;
    uint32_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf32_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_offset;
    uint32_t p_vaddr;
    uint32_t p_paddr;
    uint32_t p_filesz;
    uint32_t p_memsz;
    uint32_t p_flags;
    uint32_t p_align;
} Elf32_Phdr;

/*******************************************************************************
 * CRC32 calculation
 ******************************************************************************/
static uint32_t crc32_table[256];
static int crc32_initialized = 0;

static void init_crc32_table(void)
{
    if (crc32_initialized)
        return;

    for (uint32_t i = 0; i < 256; i++)
    {
        uint32_t crc = i;
        for (int j = 0; j < 8; j++)
        {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xEDB88320;
            else
                crc >>= 1;
        }
        crc32_table[i] = crc;
    }
    crc32_initialized = 1;
}

static uint32_t calc_crc32(const uint8_t *data, size_t len)
{
    init_crc32_table();

    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++)
    {
        crc = crc32_table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFF;
}

/*******************************************************************************
 * File loading
 ******************************************************************************/
static uint8_t *load_file(const char *filename, size_t *size)
{
    struct stat st;
    if (stat(filename, &st) != 0)
    {
        perror("stat");
        return NULL;
    }

    *size = st.st_size;

    int fd = open(filename, O_RDONLY);
    if (fd < 0)
    {
        perror("open");
        return NULL;
    }

    uint8_t *data = malloc(*size);
    if (data == NULL)
    {
        close(fd);
        return NULL;
    }

    ssize_t bytes_read = read(fd, data, *size);
    close(fd);

    if (bytes_read != (ssize_t)*size)
    {
        free(data);
        return NULL;
    }

    return data;
}

/*******************************************************************************
 * ELF parsing
 ******************************************************************************/
typedef struct {
    uint8_t *data;          /* Loadable binary image */
    size_t size;            /* Size of binary image */
    uint32_t load_addr;     /* Physical load address */
    uint32_t entry_point;   /* Entry point address */
} elf_image_t;

static bool is_elf_file(const uint8_t *data, size_t size)
{
    if (size < sizeof(Elf32_Ehdr))
        return false;
    return memcmp(data, ELFMAG, 4) == 0;
}

static bool parse_elf(const uint8_t *file_data, size_t file_size, elf_image_t *image)
{
    if (file_size < sizeof(Elf32_Ehdr))
    {
        printf("File too small for ELF header\n");
        return false;
    }

    const Elf32_Ehdr *ehdr = (const Elf32_Ehdr *)file_data;

    /* Validate ELF header */
    if (memcmp(ehdr->e_ident, ELFMAG, 4) != 0)
    {
        printf("Not an ELF file\n");
        return false;
    }

    if (ehdr->e_ident[4] != ELFCLASS32)
    {
        printf("Not a 32-bit ELF (ARM Cortex-M requires ELF32)\n");
        return false;
    }

    if (ehdr->e_ident[5] != ELFDATA2LSB)
    {
        printf("Not little-endian (ARM requires LE)\n");
        return false;
    }

    if (ehdr->e_machine != EM_ARM)
    {
        printf("Not an ARM ELF (machine type %d)\n", ehdr->e_machine);
        return false;
    }

    printf("ELF: entry=0x%08X, %d program headers\n", ehdr->e_entry, ehdr->e_phnum);

    /* Find loadable segments */
    if (ehdr->e_phoff + ehdr->e_phnum * ehdr->e_phentsize > file_size)
    {
        printf("Program header table extends past end of file\n");
        return false;
    }

    /* First pass: find load address range */
    uint32_t min_addr = 0xFFFFFFFF;
    uint32_t max_addr = 0;
    int load_count = 0;

    for (int i = 0; i < ehdr->e_phnum; i++)
    {
        const Elf32_Phdr *phdr = (const Elf32_Phdr *)(file_data + ehdr->e_phoff + i * ehdr->e_phentsize);

        if (phdr->p_type != PT_LOAD || phdr->p_filesz == 0)
            continue;

        printf("  Segment %d: paddr=0x%08X vaddr=0x%08X filesz=0x%X memsz=0x%X\n",
               i, phdr->p_paddr, phdr->p_vaddr, phdr->p_filesz, phdr->p_memsz);

        if (phdr->p_paddr < min_addr)
            min_addr = phdr->p_paddr;
        if (phdr->p_paddr + phdr->p_filesz > max_addr)
            max_addr = phdr->p_paddr + phdr->p_filesz;

        load_count++;
    }

    if (load_count == 0)
    {
        printf("No loadable segments found\n");
        return false;
    }

    /* Allocate contiguous image */
    size_t image_size = max_addr - min_addr;
    printf("  Image: 0x%08X - 0x%08X (%zu bytes from %d segments)\n",
           min_addr, max_addr, image_size, load_count);

    uint8_t *img = calloc(1, image_size);  /* Zero-fill for BSS gaps */
    if (img == NULL)
    {
        printf("Failed to allocate %zu bytes for image\n", image_size);
        return false;
    }

    /* Second pass: copy segment data */
    for (int i = 0; i < ehdr->e_phnum; i++)
    {
        const Elf32_Phdr *phdr = (const Elf32_Phdr *)(file_data + ehdr->e_phoff + i * ehdr->e_phentsize);

        if (phdr->p_type != PT_LOAD || phdr->p_filesz == 0)
            continue;

        if (phdr->p_offset + phdr->p_filesz > file_size)
        {
            printf("Segment %d extends past end of file\n", i);
            free(img);
            return false;
        }

        uint32_t offset = phdr->p_paddr - min_addr;
        memcpy(img + offset, file_data + phdr->p_offset, phdr->p_filesz);
    }

    image->data = img;
    image->size = image_size;
    image->load_addr = min_addr;
    image->entry_point = ehdr->e_entry;

    return true;
}

/*******************************************************************************
 * Boot image structure parsing (for dump analysis)
 ******************************************************************************/

/* i.MX RT boot image structures */
#define SD_BOOT_IVT_OFFSET          0x400
#define SD_BOOT_BOOTDATA_OFFSET     0x420
#define SD_BOOT_DCD_OFFSET          0x430
#define SD_BOOT_APP_OFFSET          0x1000
#define SD_BOOT_IVT_HEADER          0x412000D1
#define DUMP_CMD_MAGIC              0x504D5544  /* "DUMP" */

typedef struct {
    uint32_t hdr;
    uint32_t entry;
    uint32_t reserved1;
    uint32_t dcd;
    uint32_t boot_data;
    uint32_t self;
    uint32_t csf;
    uint32_t reserved2;
} ivt_t;

typedef struct {
    uint32_t start;
    uint32_t size;
    uint32_t plugin;
    uint32_t placeholder;
} boot_data_t;

static void hexdump(const uint8_t *data, size_t len, uint32_t base_addr)
{
    for (size_t i = 0; i < len; i += 16)
    {
        printf("%08X: ", (uint32_t)(base_addr + i));
        for (size_t j = 0; j < 16 && i + j < len; j++)
            printf("%02X ", data[i + j]);
        for (size_t j = len - i; j < 16; j++)
            printf("   ");
        printf(" |");
        for (size_t j = 0; j < 16 && i + j < len; j++)
        {
            uint8_t c = data[i + j];
            printf("%c", (c >= 0x20 && c < 0x7f) ? c : '.');
        }
        printf("|\n");
    }
}

static void analyze_boot_image(const uint8_t *data, size_t len)
{
    printf("\n=== SD Card Boot Image Analysis ===\n\n");

    /* Dump first 512 bytes (sector 0) */
    printf("Sector 0 (offset 0x000):\n");
    hexdump(data, 128, 0);
    printf("  ...\n");

    if (len < SD_BOOT_IVT_OFFSET + sizeof(ivt_t))
    {
        printf("\nData too short for IVT analysis\n");
        return;
    }

    /* Dump sector 2 containing IVT */
    printf("\nSector 2 (offset 0x400 - IVT/boot_data/DCD start):\n");
    hexdump(data + 0x400, 0x80, 0x400);

    /* Parse IVT at offset 0x400 */
    const ivt_t *ivt = (const ivt_t *)(data + SD_BOOT_IVT_OFFSET);

    printf("\n--- IVT (Image Vector Table) @ 0x400 ---\n");
    printf("  hdr:       0x%08X %s\n", ivt->hdr,
           (ivt->hdr == SD_BOOT_IVT_HEADER) ? "(VALID)" : "(INVALID!)");
    printf("  entry:     0x%08X (entry point address)\n", ivt->entry);
    printf("  reserved1: 0x%08X\n", ivt->reserved1);
    printf("  dcd:       0x%08X (DCD address, 0=none)\n", ivt->dcd);
    printf("  boot_data: 0x%08X (boot_data pointer)\n", ivt->boot_data);
    printf("  self:      0x%08X (IVT self-pointer)\n", ivt->self);
    printf("  csf:       0x%08X (CSF address, 0=unsigned)\n", ivt->csf);
    printf("  reserved2: 0x%08X\n", ivt->reserved2);

    /* Validate IVT pointers */
    if (ivt->hdr == SD_BOOT_IVT_HEADER)
    {
        printf("\nIVT Pointer Analysis:\n");
        if (ivt->self != 0x20000400)
            printf("  WARNING: self should be 0x20000400 for SD boot, got 0x%08X\n", ivt->self);
        if (ivt->boot_data != 0x20000420)
            printf("  WARNING: boot_data should be 0x20000420 for SD boot, got 0x%08X\n", ivt->boot_data);
        if (ivt->dcd != 0 && ivt->dcd != 0x20000430)
            printf("  WARNING: dcd should be 0x20000430 for SDRAM boot, got 0x%08X\n", ivt->dcd);
    }

    /* Parse boot_data at offset 0x420 */
    const boot_data_t *bd = (const boot_data_t *)(data + SD_BOOT_BOOTDATA_OFFSET);

    printf("\n--- boot_data @ 0x420 ---\n");
    printf("  start:       0x%08X (RAM start address for copy)\n", bd->start);
    printf("  size:        0x%08X (%u bytes)\n", bd->size, bd->size);
    printf("  plugin:      0x%08X\n", bd->plugin);
    printf("  placeholder: 0x%08X\n", bd->placeholder);

    /* Validate boot_data */
    if (ivt->hdr == SD_BOOT_IVT_HEADER)
    {
        uint32_t expected_entry_offset = ivt->entry - bd->start;
        printf("\nboot_data Analysis:\n");
        printf("  Entry offset from start: 0x%X\n", expected_entry_offset);
        if (bd->start >= 0x80000000)
        {
            printf("  Loading to SDRAM: yes (0x%08X)\n", bd->start);
            if (ivt->dcd == 0)
                printf("  WARNING: DCD=0 but loading to SDRAM - SDRAM won't be initialized!\n");
        }
        if (expected_entry_offset != 0x1000 && expected_entry_offset != 0x14F9 &&
            (expected_entry_offset < 0x1000 || expected_entry_offset > 0x2000))
        {
            printf("  WARNING: Entry offset 0x%X seems unusual\n", expected_entry_offset);
        }
    }

    /* Check for DCD at offset 0x430 */
    if (len >= SD_BOOT_DCD_OFFSET + 4)
    {
        const uint8_t *dcd = data + SD_BOOT_DCD_OFFSET;
        printf("\n--- DCD @ 0x430 ---\n");
        if (dcd[0] == 0xD2)
        {
            uint16_t dcd_len = (dcd[1] << 8) | dcd[2];
            printf("  Tag:     0x%02X (DCD_HEADER)\n", dcd[0]);
            printf("  Length:  0x%04X (%u bytes)\n", dcd_len, dcd_len);
            printf("  Version: 0x%02X\n", dcd[3]);
            printf("  First 16 bytes:\n");
            hexdump(dcd, 16, SD_BOOT_DCD_OFFSET);
        }
        else
        {
            printf("  No DCD present (first byte: 0x%02X)\n", dcd[0]);
        }
    }

    /* Show start of firmware area at offset 0x1000 */
    if (len >= SD_BOOT_APP_OFFSET + 64)
    {
        printf("\n--- Firmware @ 0x1000 ---\n");
        printf("First 64 bytes:\n");
        hexdump(data + SD_BOOT_APP_OFFSET, 64, SD_BOOT_APP_OFFSET);

        /* For ARM Cortex-M, first word is stack pointer, second is reset vector */
        uint32_t sp = *(uint32_t *)(data + SD_BOOT_APP_OFFSET);
        uint32_t reset = *(uint32_t *)(data + SD_BOOT_APP_OFFSET + 4);
        printf("\nVector table interpretation:\n");
        printf("  Initial SP: 0x%08X\n", sp);
        printf("  Reset:      0x%08X\n", reset);

        if (ivt->hdr == SD_BOOT_IVT_HEADER && reset != 0 && reset != 0xFFFFFFFF)
        {
            /* Check if reset vector matches IVT entry */
            if ((reset & ~1) != (ivt->entry & ~1))
            {
                printf("  WARNING: Reset vector 0x%08X doesn't match IVT entry 0x%08X\n",
                       reset, ivt->entry);
            }
        }
    }

    printf("\n=== End Analysis ===\n");
}

/*******************************************************************************
 * Network communication
 ******************************************************************************/
static int recv_response(int sock, char *buf, size_t bufsize)
{
    struct timeval tv;
    tv.tv_sec = RECV_TIMEOUT_SEC;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    ssize_t n = recv(sock, buf, bufsize - 1, 0);
    if (n <= 0)
    {
        if (n == 0)
            printf("Connection closed by server\n");
        else
            perror("recv");
        return -1;
    }
    buf[n] = '\0';
    return n;
}

/*******************************************************************************
 * Dump command
 ******************************************************************************/
static int do_dump(const char *ip_addr, int sector_count)
{
    printf("Dumping %d sectors from SD card on %s...\n", sector_count, ip_addr);

    /* Connect */
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("socket");
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(FIRMWARE_RECEIVER_PORT);
    if (inet_pton(AF_INET, ip_addr, &addr.sin_addr) != 1)
    {
        printf("Invalid IP address: %s\n", ip_addr);
        close(sock);
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0)
    {
        perror("connect");
        close(sock);
        return 1;
    }

    printf("Connected!\n");

    /* Send DUMP command (8 bytes: "DUMP" + sector count) */
    uint8_t cmd[8];
    memcpy(cmd, "DUMP", 4);
    *(uint32_t *)(cmd + 4) = sector_count;

    if (send(sock, cmd, sizeof(cmd), 0) != sizeof(cmd))
    {
        perror("send dump command");
        close(sock);
        return 1;
    }

    printf("Receiving %d sectors (%d bytes)...\n", sector_count, sector_count * 512);

    /* Receive data */
    size_t total_size = sector_count * 512;
    uint8_t *data = malloc(total_size);
    if (data == NULL)
    {
        printf("Failed to allocate %zu bytes\n", total_size);
        close(sock);
        return 1;
    }

    size_t received = 0;
    struct timeval tv;
    tv.tv_sec = 30;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    while (received < total_size)
    {
        ssize_t n = recv(sock, data + received, total_size - received, 0);
        if (n <= 0)
        {
            if (n == 0)
                printf("Connection closed by server\n");
            else if (errno == EAGAIN || errno == EWOULDBLOCK)
                printf("Timeout waiting for data\n");
            else
                perror("recv");
            break;
        }
        received += n;
        printf("\r  %zu / %zu bytes", received, total_size);
        fflush(stdout);
    }
    printf("\n");

    close(sock);

    if (received < total_size)
    {
        printf("WARNING: Only received %zu of %zu bytes\n", received, total_size);
    }

    if (received > 0)
    {
        /* Analyze the boot image */
        analyze_boot_image(data, received);

        /* Also save to file for later analysis */
        FILE *f = fopen("sd_dump.bin", "wb");
        if (f)
        {
            fwrite(data, 1, received, f);
            fclose(f);
            printf("\nDump saved to sd_dump.bin\n");
        }
    }

    free(data);
    return (received == total_size) ? 0 : 1;
}

/*******************************************************************************
 * Main
 ******************************************************************************/
int main(int argc, char *argv[])
{
    if (argc < 3)
    {
        printf("Firmware Sender for i.MX RT1060 SD Boot\n");
        printf("\n");
        printf("Usage: %s <ip_address> <firmware.bin|.elf> [load_addr]\n", argv[0]);
        printf("       %s <ip_address> --dump [sector_count]\n", argv[0]);
        printf("\n");
        printf("  ip_address   - IP address of the RT1060 (e.g., 10.0.1.1)\n");
        printf("  firmware     - Binary (.bin) or ELF (.elf) file to send\n");
        printf("  load_addr    - Optional RAM load address (default: auto-detect)\n");
        printf("  --dump       - Read and analyze SD card boot image\n");
        printf("  sector_count - Number of sectors to read (default: 16 = 8KB)\n");
        printf("\n");
        printf("ELF files:\n");
        printf("  - Entry point and load address extracted from ELF headers\n");
        printf("  - All PT_LOAD segments combined into a single image\n");
        printf("  - Recommended for SD boot builds\n");
        printf("\n");
        printf("Binary files:\n");
        printf("  - Entry point read from vector table (offset 4)\n");
        printf("  - Load address must be specified or defaults to 0\n");
        printf("\n");
        printf("Examples:\n");
        printf("  %s 10.0.1.1 build-sdboot/mimxrt1060-sdboot.elf\n", argv[0]);
        printf("  %s 10.0.1.1 --dump 32   # Read 32 sectors (16KB)\n", argv[0]);
        return 1;
    }

    /* Check for --dump command */
    if (strcmp(argv[2], "--dump") == 0)
    {
        int sectors = (argc > 3) ? atoi(argv[3]) : 16;
        if (sectors <= 0 || sectors > 256)
            sectors = 16;
        return do_dump(argv[1], sectors);
    }

    const char *ip_addr = argv[1];
    const char *filename = argv[2];
    uint32_t user_load_addr = (argc > 3) ? strtoul(argv[3], NULL, 0) : 0;
    bool user_specified_addr = (argc > 3);

    /* Load file */
    size_t file_size;
    uint8_t *file_data = load_file(filename, &file_size);
    if (file_data == NULL)
    {
        printf("Failed to load %s\n", filename);
        return 1;
    }

    printf("File: %s (%zu bytes)\n", filename, file_size);

    /* Prepare firmware data */
    uint8_t *fw_data;
    size_t fw_size;
    uint32_t load_addr;
    uint32_t entry_point;

    if (is_elf_file(file_data, file_size))
    {
        printf("\nParsing ELF file...\n");

        elf_image_t image;
        if (!parse_elf(file_data, file_size, &image))
        {
            free(file_data);
            return 1;
        }

        fw_data = image.data;
        fw_size = image.size;
        load_addr = user_specified_addr ? user_load_addr : image.load_addr;
        entry_point = image.entry_point;

        printf("\nELF summary:\n");
        printf("  Load address: 0x%08X\n", load_addr);
        printf("  Entry point:  0x%08X\n", entry_point);
        printf("  Image size:   %zu bytes\n", fw_size);

        free(file_data);
        file_data = NULL;
    }
    else
    {
        printf("\nRaw binary file\n");

        fw_data = file_data;
        fw_size = file_size;
        load_addr = user_specified_addr ? user_load_addr : 0;

        /* For binary: entry point from vector table offset 4 (Reset_Handler) */
        if (fw_size >= 8)
        {
            uint32_t reset_vector = *(uint32_t *)(fw_data + 4);
            entry_point = reset_vector;
            printf("  Reset vector: 0x%08X (from vector table)\n", reset_vector);
        }
        else
        {
            entry_point = load_addr;
            printf("  Warning: file too small for vector table, using load_addr as entry\n");
        }

        printf("  Load address: 0x%08X%s\n", load_addr,
               user_specified_addr ? " (user specified)" : " (default)");
    }

    /* Validate addresses for SD boot */
    if (load_addr >= 0x80000000 && load_addr < 0x82000000)
    {
        printf("\nSD Boot mode (SDRAM): OK\n");
    }
    else if (load_addr >= 0x60000000 && load_addr < 0x70000000)
    {
        printf("\nWARNING: Load address 0x%08X is in XIP flash region!\n", load_addr);
        printf("  SD boot requires RAM-linked binary (0x80000000+)\n");
        printf("  Build with 'make sdboot' for SD card boot.\n");
    }
    else if (load_addr == 0)
    {
        printf("\nWARNING: Load address is 0 (ITCM)\n");
        printf("  This may work for small images but is unusual for SD boot.\n");
    }

    /* Calculate entry offset */
    uint32_t entry_offset = entry_point - load_addr;
    printf("\nEntry offset: 0x%X (entry 0x%08X - load 0x%08X)\n",
           entry_offset, entry_point, load_addr);

    /* Calculate CRC32 */
    uint32_t crc = calc_crc32(fw_data, fw_size);
    printf("CRC32: 0x%08X\n", crc);

    /* Build header */
    firmware_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = FIRMWARE_MAGIC;
    hdr.size = fw_size;
    hdr.entry_offset = entry_offset;
    hdr.crc32 = crc;
    hdr.load_addr = load_addr;

    /* Connect to target */
    printf("\nConnecting to %s:%d...\n", ip_addr, FIRMWARE_RECEIVER_PORT);

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("socket");
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(FIRMWARE_RECEIVER_PORT);
    if (inet_pton(AF_INET, ip_addr, &addr.sin_addr) != 1)
    {
        printf("Invalid IP address: %s\n", ip_addr);
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) != 0)
    {
        perror("connect");
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    printf("Connected!\n");

    /* Send header */
    printf("Sending header...\n");
    if (send(sock, &hdr, sizeof(hdr), 0) != sizeof(hdr))
    {
        perror("send header");
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    /* Wait for ACK */
    char resp[64];
    if (recv_response(sock, resp, sizeof(resp)) < 0)
    {
        printf("No response to header\n");
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    if (strncmp(resp, "ACK", 3) != 0)
    {
        printf("Header rejected: %s\n", resp);
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    printf("Header accepted, sending firmware data...\n");

    /* Send firmware data in chunks */
    size_t sent = 0;
    size_t chunk_size = 32768;  /* 32KB chunks */

    while (sent < fw_size)
    {
        size_t remaining = fw_size - sent;
        size_t to_send = (remaining < chunk_size) ? remaining : chunk_size;

        ssize_t n = send(sock, fw_data + sent, to_send, 0);
        if (n <= 0)
        {
            perror("send data");
            close(sock);
            if (fw_data != file_data) free(fw_data);
            else free(file_data);
            return 1;
        }

        sent += n;

        /* Progress */
        int pct = (int)(sent * 100 / fw_size);
        printf("\r  %zu / %zu bytes (%d%%)", sent, fw_size, pct);
        fflush(stdout);
    }

    printf("\n\nWaiting for result...\n");

    /* Wait for final response */
    if (recv_response(sock, resp, sizeof(resp)) < 0)
    {
        printf("No final response\n");
        close(sock);
        if (fw_data != file_data) free(fw_data);
        else free(file_data);
        return 1;
    }

    printf("Response: %s\n", resp);

    close(sock);
    if (fw_data != file_data) free(fw_data);
    else free(file_data);

    if (strncmp(resp, "OK", 2) == 0)
    {
        printf("\nSUCCESS: Firmware written to SD card!\n");
        printf("\nTo boot from SD card:\n");
        printf("  1. Set SW7 to: 1=ON, 2=OFF, 3=ON, 4=OFF\n");
        printf("  2. Reset the board\n");
        return 0;
    }
    else
    {
        printf("\nFAILED: %s\n", resp);
        return 1;
    }
}
