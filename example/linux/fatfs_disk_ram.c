#include "fatfs_disk_mmc.h"
#include "fatfs_port.h"
#include <string.h>

static DiskIo_t disk;

#define RAM_DISK_SECTION_SIZE   (512)
#define RAM_DISK_SECTION_COUNT  (256)
static char ram_buf[RAM_DISK_SECTION_COUNT][RAM_DISK_SECTION_SIZE];
static FATFS g_fs;
static BYTE g_work[FF_MAX_SS];

static DSTATUS m_disk_status(void)
{
    return 0;
}

static DSTATUS m_disk_initialize(void)
{
    return 0;
}

static int ram_range_ok(LBA_t sector, UINT count)
{
    if (sector >= RAM_DISK_SECTION_COUNT) {
        return 0;
    }
    if (count > RAM_DISK_SECTION_COUNT - (UINT)sector) {
        return 0;
    }
    return 1;
}

static DRESULT m_disk_read(BYTE *buff, LBA_t sector, UINT count)
{
    if (!buff || !ram_range_ok(sector, count)) {
        return RES_ERROR;
    }
    memcpy(buff, &ram_buf[sector], count * RAM_DISK_SECTION_SIZE);
    return RES_OK;
}

static DRESULT m_disk_write(const BYTE *buff, LBA_t sector, UINT count)
{
    if (!buff || !ram_range_ok(sector, count)) {
        return RES_ERROR;
    }
    memcpy(&ram_buf[sector], buff, count * RAM_DISK_SECTION_SIZE);
    return RES_OK;
}

static DRESULT m_disk_ioctl(BYTE cmd, void *buff)
{
    switch(cmd)
    {
        case CTRL_SYNC:
        break;
        case GET_SECTOR_COUNT:
            *(WORD*)buff = RAM_DISK_SECTION_COUNT;
        break;
        case GET_SECTOR_SIZE:
            *(WORD*)buff = RAM_DISK_SECTION_SIZE;
        break;
        case GET_BLOCK_SIZE:
            *(WORD*)buff = 1;
        break;
        case CTRL_TRIM:
        break;
    }
    return RES_OK;
}

int ram_disk_init(void)
{
    FRESULT res;
    disk.disk_initialize = m_disk_initialize;
    disk.disk_ioctl = m_disk_ioctl;
    disk.disk_read = m_disk_read;
    disk.disk_status = m_disk_status;
    disk.disk_write = m_disk_write;
    if(f_disk_regist(&disk, "RAM", 0) == -1)
    {
        printf("RAM disk regist ERROR!\r\n");
        return FR_DISK_ERR;
    }

    /* Mount FatFS first to create filesystem if needed, then unmount for VFS to take over */
    res = f_mount(&g_fs, disk.disk_path, 1);
    if (res == FR_NO_FILESYSTEM)
    {
        res = f_mkfs(disk.disk_path, 0, g_work, sizeof(g_work));
        res = f_mount(NULL, disk.disk_path, 1);
        res = f_mount(&g_fs, disk.disk_path, 1);
    }

    if(res == FR_OK)
    {
        printf("RAM fs init OK!\r\n");
        /* Unmount so VFS can take control */
        f_mount(NULL, disk.disk_path, 1);
    }
    else
    {
        printf("RAM fs init ERROR!\r\n");
    }
    return res;
}

const char* ram_disk_get_path(void)
{
    return disk.disk_path;
}