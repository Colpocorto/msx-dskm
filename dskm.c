 /* @Todo: implement error checking when adding files
 * 
 * @Todo: implement undelete command
 * 
 * @Todo: implement quiet option 
 * 
 * @Todo: implement timestamp handling
 * 
 * @Todo: implement attribute handling
 * 
 * @Todo: implement VOL name changing
 * 
 * @Todo: implement DSK type conversion
 *
 * @Todo: support subdirectories (v2.0)
 * 
 */
#include <dirent.h>
#include <regex.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <sys/utime.h>

#if defined (__unix__) || defined (__APPLE__) || defined (__linux__) || defined (__gnu_linux__)
#define path_separator "/"
typedef struct dirent st_dirent;
typedef struct stat st_stat;
#else
#define DIR _DIR
#define memccpy(x) _memccpy(x)
#define opendir(x) _opendir(x)
#define path_separator "\\"
#define readdir(x) _readdir(x)
#define regfree(x) _regfree(x)
#define strdup(x) _strdup(x)
#define stat(x,y) _stat(x,y)
#define strcasecmp(x,y) _strcasecmp(x,y)
#define utimbuf _utimbuf
#define utime(x,y) _utime(x,y)
#define REG_ICASE _REG_ICASE
#define REG_NOSUB _REG_NOSUB

typedef struct _dirent st_dirent;
typedef struct _stat st_stat;
#endif

//define constants
#define MAX_ARGS    112
#define DS_SIZE 737280
#define SS_SIZE 368640
#define SEC_SIZE 512
#define APP_VER 0.1
#define APP_TITLE "DSKM - MSX disk image manipulator"
#define DEL_CHAR 0xe5

//define error constants
#define E_ADD_ROOT_DIR_FULL 0x80001000
#define E_ADD_ROOT_NO_FREE_SPACE 0x80001001
#define E_ADD_OPEN 0x80001002
#define E_ADD_LONG_NAME 0x80001003

typedef unsigned char byte;

typedef enum {
    single_sided,
    double_sided
} disk_type;

typedef enum {
    MSXDOS1,
    MSXDOS2
} dos_version;

struct dsk_options {
    dos_version version;
    disk_type disk;
    bool confirm;
    bool quiet;
};

struct msx_disk {
    char filename[255 * 2]; //255 + unicode 16
    struct BPB *bpb;
    disk_type dt;
    int data_clusters;
    byte *buffer;
    byte *fat;
    byte *fat2;
    byte *directory;
    byte *data;
};

struct BPB {
    //PBP DOS 2.0 members
    byte bytes_per_sector[2]; //bytes per logical sectors (512)
    byte sectors_per_cluster; //logical sectors per cluster (2))
    byte reserved_sectors[2]; //number of reserved sectors (1)
    byte number_of_fats; //number of FATs (usually 2) (2))
    byte root_entries[2]; //number of file or subdirs on the root dir (112))
    byte number_of_sectors[2]; //total logical sectors
    byte media_descriptor; //usually 0xf8 or 0xf9
    byte sectors_per_fat[2];

    //PBP DOS 3.0 members
    byte sectors_per_track[2];
    byte number_of_heads[2];
    byte hidden_sectors[2];
};

struct boot_sector_dos1 {
    byte jmp[3];
    byte vol_name[8];
    struct BPB bpb;
    byte z80_boot_code[0x200 - 0x1e];
};

struct boot_sector_dos2 {
    byte jmp[3];
    byte vol_name[8];
    struct BPB bpb;
    byte jmp_boot_code[2]; //always should be {0x18,0x10}
    byte dos2_vol_signature[6]; //always should be "VOL_ID"
    byte undel_flag;
    byte serial[4];
    byte reserved[5];
    byte z80_boot_code[0x1fe - 0x30];
};

union boot_sector {
    struct boot_sector_dos1 dos1;
    struct boot_sector_dos2 dos2;
};

struct file_entry {
    byte filename[8];
    byte ext[3];
    byte attrib;
    byte user_attrib;
    byte deleted_char;
    byte time[2];
    byte date[2];
    byte last_acc_date[2];
    byte rights[2];
    byte last_mod_time[2];
    byte last_mod_date[2];
    byte start_cluster[2];
    byte size[4];
};

byte DOS2_DD_BOOT[] = {
    0xeb, 0xfe, 0x90, 0x44, 0x53, 0x4b, 0x4d, 0x5f,
    0x56, 0x31, 0x20, 0x00, 0x02, 0x02, 0x01, 0x00,
    0x02, 0x70, 0x00, 0xa0, 0x05, 0xf9, 0x03, 0x00,
    0x09, 0x00, 0x02, 0x00, 0x00, 0x00, 0x18, 0x10,
    0x56, 0x4f, 0x4c, 0x5f, 0x49, 0x44, 0x00, 0x5b,
    0x4e, 0x02, 0x19, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xd0, 0xed, 0x53, 0x6a, 0xc0, 0x32, 0x72, 0xc0,
    0x36, 0x67, 0x23, 0x36, 0xc0, 0x31, 0x1f, 0xf5,
    0x11, 0xab, 0xc0, 0x0e, 0x0f, 0xcd, 0x7d, 0xf3,
    0x3c, 0x28, 0x26, 0x11, 0x00, 0x01, 0x0e, 0x1a,
    0xcd, 0x7d, 0xf3, 0x21, 0x01, 0x00, 0x22, 0xb9,
    0xc0, 0x21, 0x00, 0x3f, 0x11, 0xab, 0xc0, 0x0e,
    0x27, 0xcd, 0x7d, 0xf3, 0xc3, 0x00, 0x01, 0x69,
    0xc0, 0xcd, 0x00, 0x00, 0x79, 0xe6, 0xfe, 0xd6,
    0x02, 0xf6, 0x00, 0xca, 0x22, 0x40, 0x11, 0x85,
    0xc0, 0x0e, 0x09, 0xcd, 0x7d, 0xf3, 0x0e, 0x07,
    0xcd, 0x7d, 0xf3, 0x18, 0xb8, 0x42, 0x6f, 0x6f,
    0x74, 0x20, 0x65, 0x72, 0x72, 0x6f, 0x72, 0x0d,
    0x0a, 0x50, 0x72, 0x65, 0x73, 0x73, 0x20, 0x61,
    0x6e, 0x79, 0x20, 0x6b, 0x65, 0x79, 0x20, 0x66,
    0x6f, 0x72, 0x20, 0x72, 0x65, 0x74, 0x72, 0x79,
    0x0d, 0x0a, 0x24, 0x00, 0x4d, 0x53, 0x58, 0x44,
    0x4f, 0x53, 0x20, 0x20, 0x53, 0x59, 0x53, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

byte DOS2_SD_BOOT[] = {
    0xeb, 0xfe, 0x90, 0x44, 0x53, 0x4b, 0x4d, 0x5f,
    0x56, 0x31, 0x20, 0x00, 0x02, 0x02, 0x01, 0x00,
    0x02, 0x70, 0x00, 0xd0, 0x02, 0xf8, 0x02, 0x00,
    0x09, 0x00, 0x01, 0x00, 0x00, 0x00, 0x18, 0x10,
    0x56, 0x4f, 0x4c, 0x5f, 0x49, 0x44, 0x00, 0x3a,
    0x48, 0x06, 0x65, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xd0, 0xed, 0x53, 0x6a, 0xc0, 0x32, 0x72, 0xc0,
    0x36, 0x67, 0x23, 0x36, 0xc0, 0x31, 0x1f, 0xf5,
    0x11, 0xab, 0xc0, 0x0e, 0x0f, 0xcd, 0x7d, 0xf3,
    0x3c, 0x28, 0x26, 0x11, 0x00, 0x01, 0x0e, 0x1a,
    0xcd, 0x7d, 0xf3, 0x21, 0x01, 0x00, 0x22, 0xb9,
    0xc0, 0x21, 0x00, 0x3f, 0x11, 0xab, 0xc0, 0x0e,
    0x27, 0xcd, 0x7d, 0xf3, 0xc3, 0x00, 0x01, 0x69,
    0xc0, 0xcd, 0x00, 0x00, 0x79, 0xe6, 0xfe, 0xd6,
    0x02, 0xf6, 0x00, 0xca, 0x22, 0x40, 0x11, 0x85,
    0xc0, 0x0e, 0x09, 0xcd, 0x7d, 0xf3, 0x0e, 0x07,
    0xcd, 0x7d, 0xf3, 0x18, 0xb8, 0x42, 0x6f, 0x6f,
    0x74, 0x20, 0x65, 0x72, 0x72, 0x6f, 0x72, 0x0d,
    0x0a, 0x50, 0x72, 0x65, 0x73, 0x73, 0x20, 0x61,
    0x6e, 0x79, 0x20, 0x6b, 0x65, 0x79, 0x20, 0x66,
    0x6f, 0x72, 0x20, 0x72, 0x65, 0x74, 0x72, 0x79,
    0x0d, 0x0a, 0x24, 0x00, 0x4d, 0x53, 0x58, 0x44,
    0x4f, 0x53, 0x20, 0x20, 0x53, 0x59, 0x53, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

byte DOS1_SD_BOOT[] = {
    0xeb, 0xfe, 0x90, 0x44, 0x53, 0x4b, 0x4d, 0x5f,
    0x56, 0x31, 0x20, 0x00, 0x02, 0x02, 0x01, 0x00,
    0x02, 0x70, 0x00, 0xd0, 0x02, 0xf8, 0x02, 0x00,
    0x09, 0x00, 0x01, 0x00, 0x00, 0x00, 0xd0, 0xed,
    0x53, 0x59, 0xc0, 0x32, 0xc4, 0xc0, 0x36, 0x56,
    0x23, 0x36, 0xc0, 0x31, 0x1f, 0xf5, 0x11, 0x9f,
    0xc0, 0x0e, 0x0f, 0xcd, 0x7d, 0xf3, 0x3c, 0xca,
    0x63, 0xc0, 0x11, 0x00, 0x01, 0x0e, 0x1a, 0xcd,
    0x7d, 0xf3, 0x21, 0x01, 0x00, 0x22, 0xad, 0xc0,
    0x21, 0x00, 0x3f, 0x11, 0x9f, 0xc0, 0x0e, 0x27,
    0xcd, 0x7d, 0xf3, 0xc3, 0x00, 0x01, 0x58, 0xc0,
    0xcd, 0x00, 0x00, 0x79, 0xe6, 0xfe, 0xfe, 0x02,
    0xc2, 0x6a, 0xc0, 0x3a, 0xc4, 0xc0, 0xa7, 0xca,
    0x22, 0x40, 0x11, 0x79, 0xc0, 0x0e, 0x09, 0xcd,
    0x7d, 0xf3, 0x0e, 0x07, 0xcd, 0x7d, 0xf3, 0x18,
    0xb2, 0x42, 0x6f, 0x6f, 0x74, 0x20, 0x65, 0x72,
    0x72, 0x6f, 0x72, 0x0d, 0x0a, 0x50, 0x72, 0x65,
    0x73, 0x73, 0x20, 0x61, 0x6e, 0x79, 0x20, 0x6b,
    0x65, 0x79, 0x20, 0x66, 0x6f, 0x72, 0x20, 0x72,
    0x65, 0x74, 0x72, 0x79, 0x0d, 0x0a, 0x24, 0x00,
    0x4d, 0x53, 0x58, 0x44, 0x4f, 0x53, 0x20, 0x20,
    0x53, 0x59, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

byte DOS1_DD_BOOT[] = {
    0xeb, 0xfe, 0x90, 0x44, 0x53, 0x4b, 0x4d, 0x5f,
    0x56, 0x31, 0x20, 0x00, 0x02, 0x02, 0x01, 0x00,
    0x02, 0x70, 0x00, 0xa0, 0x05, 0xf9, 0x03, 0x00,
    0x09, 0x00, 0x02, 0x00, 0x00, 0x00, 0xd0, 0xed,
    0x53, 0x59, 0xc0, 0x32, 0xc4, 0xc0, 0x36, 0x56,
    0x23, 0x36, 0xc0, 0x31, 0x1f, 0xf5, 0x11, 0x9f,
    0xc0, 0x0e, 0x0f, 0xcd, 0x7d, 0xf3, 0x3c, 0xca,
    0x63, 0xc0, 0x11, 0x00, 0x01, 0x0e, 0x1a, 0xcd,
    0x7d, 0xf3, 0x21, 0x01, 0x00, 0x22, 0xad, 0xc0,
    0x21, 0x00, 0x3f, 0x11, 0x9f, 0xc0, 0x0e, 0x27,
    0xcd, 0x7d, 0xf3, 0xc3, 0x00, 0x01, 0x58, 0xc0,
    0xcd, 0x00, 0x00, 0x79, 0xe6, 0xfe, 0xfe, 0x02,
    0xc2, 0x6a, 0xc0, 0x3a, 0xc4, 0xc0, 0xa7, 0xca,
    0x22, 0x40, 0x11, 0x79, 0xc0, 0x0e, 0x09, 0xcd,
    0x7d, 0xf3, 0x0e, 0x07, 0xcd, 0x7d, 0xf3, 0x18,
    0xb2, 0x42, 0x6f, 0x6f, 0x74, 0x20, 0x65, 0x72,
    0x72, 0x6f, 0x72, 0x0d, 0x0a, 0x50, 0x72, 0x65,
    0x73, 0x73, 0x20, 0x61, 0x6e, 0x79, 0x20, 0x6b,
    0x65, 0x79, 0x20, 0x66, 0x6f, 0x72, 0x20, 0x72,
    0x65, 0x74, 0x72, 0x79, 0x0d, 0x0a, 0x24, 0x00,
    0x4d, 0x53, 0x58, 0x44, 0x4f, 0x53, 0x20, 0x20,
    0x53, 0x59, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

int add_file(struct msx_disk *dsk, char *filename, struct dsk_options *p);
void add_files(char *filename, char *filemask[], int maskcount, struct dsk_options *o);
bool ask_confirmation(struct dsk_options *o);
bool pattern_matches(char *filename, char *mask);
bool create_dsk(char *filename, struct dsk_options *o);
void delete_file(struct msx_disk *dsk, struct file_entry *file, bool remove_from_dir);
void delete_files(char *filename, char *filelist[], int filecount, struct dsk_options *o);
bool dumpBootSector(char *filename, struct dsk_options *o);
void extract_file(struct msx_disk *dsk, struct file_entry *file, char *dosname);
void extract_files(char *filename, char *filemask[], int filecount, struct dsk_options *o);
struct BPB *get_bpb(byte *buffer);
byte *get_buffer(disk_type dt);
byte *get_data(byte *buffer, struct BPB *bpb);
int get_fat12_cluster(int cluster, byte *fat);
int get_fat_chain(byte *fat, int chain[], int cluster, int count);
int get_file_size(char *file_name);
char *get_filename_str(byte *file, byte *ext);
int get_files(struct file_entry *files[], byte *directory);
byte *get_first_fat(byte *buffer, struct BPB *bpb);
int get_free_clusters(int clusters[], struct msx_disk *dsk);
struct file_entry *get_free_entry(struct msx_disk *dsk);
int get_mod_date(char *file_name);
int get_mod_time(char *file_name);
byte *get_root_dir(byte *buffer, struct BPB *bpb);
byte *get_second_fat(byte *buffer, struct BPB *bpb);
int get_unsigned_16bit(byte *p);
int get_unsigned_32bit(byte *p);
byte *get_vol_name(byte *buffer);
bool is_valid_83(char *filename);
void list_files(char *filename, char *filelist[], int filecount, struct dsk_options *o);
bool multipattern_matches(char *maskList[], int filecount, char *filename);
char *print_filename(struct file_entry *f);
int populate_file_args(char *argv[], int argc, char *fargs[]);
int populate_option_args(char *argv[], int argc, struct dsk_options *o);
struct msx_disk read_dsk(char *file_name);
char * format_mod_date(struct tm *st);
char * format_mod_time(struct tm *st);
struct file_entry *search_file(struct file_entry *files[], int count, char *file_name);
void set_fat12_cluster(int cluster, int value, byte *fat);
void set_filename_str(char *dosname, struct file_entry *file);
void set_unsigned_16bit(int value, byte *p);
void set_unsigned_32bit(int value, byte *p);
void timestamp_to_tm(struct tm *st, struct file_entry *fe);
void title(void);
void usage(void);
char *wildcard_to_regex(char *pattern);
bool write_boot(char *filename, struct dsk_options *o);
void write_boot_sector(byte *buffer, struct dsk_options *o);
void write_dos2_serial(struct msx_disk *dsk);
bool write_dsk(struct msx_disk *dsk);

void debug_print_chain(int chain[], int count);

int main(int argc, char *argv[]) {
    title();

    if (argc < 3) {
        usage(); //no parameters given
        return 0;
    }

    char *fileList[MAX_ARGS];
    int filecount = populate_file_args(argv, argc, fileList);

    struct dsk_options opt;
    populate_option_args(argv, argc, &opt);

    switch (*argv[1] | 0x20) { //force lower case

        case 'a':
            printf("Warning: adding operation will overwrite existing files.\n");
            if (ask_confirmation(&opt)) {
                if (filecount == 0) {
                    fileList[0] = "*.*";
                    filecount++;
                }
                add_files(argv[2], fileList, filecount, &opt);
            }
            break;
        case 'c':
            printf("Creating file...");
            create_dsk(argv[2], &opt);
            printf(" done!\n");
            break;
        case 'd':
            printf("Deleting files in dsk image: \n\n");
            if (ask_confirmation(&opt)) {
                if (filecount == 0) {
                    fileList[0] = "*.*";
                    filecount++;
                }
                delete_files(argv[2], fileList, filecount, &opt);
            } else {
                printf("Operation aborted.\n\n");
            }

            break;
        case 'l':
            printf("List of files in dsk image:\n\n");
            if (filecount == 0) {
                fileList[0] = "*.*";
                filecount++;
            }
            list_files(argv[2], fileList, filecount, &opt);

            break;
        case 'm':
            printf("Writing boot sector... ");

            (write_boot(argv[2], &opt)) ? printf("Ok.\n\n") : printf("Failed!\n\n");
            break;
        case 'n':
            printf("n command to be implemented\n");
            break;
        case 'o':
            printf("o command to be implemented\n");
            break;
        case 'p':
            printf("Dumping boot sector...");
            dumpBootSector(argv[2], &opt);
            break;
        case 'u':
            printf("u command to be implemented\n");
            break;
        case 'x':
            printf("Warning: extracting operation will overwrite existing files.\n");
            if (ask_confirmation(&opt)) {
                if (filecount == 0) {
                    fileList[0] = "*.*";
                    filecount++;
                }
                extract_files(argv[2], fileList, filecount, &opt);
            }

            break;

            //hidden command for debugging
        case 'g':
            printf("Match: %d\n\n", (int) is_valid_83(argv[2]));
            break;

        default:
            usage();

            break;
    }

    return 0; //exit with no errors

}

int populate_file_args(char *argv[], int argc, char *fargs[]) {

    int count = 0;

    //argc[0]   executable path
    //argc[1]   command
    //argc[2]   dsk file
    //argc[3..n]    params / options

    for (int i = 3; i < argc; i++) {
        if (*argv[i] != '-') {

            fargs[count++] = strdup(argv[i]);
        }
    }

    return count;

}

int populate_option_args(char *argv[], int argc, struct dsk_options *o) {

    int count = 0;

    //argc[0]   executable path
    //argc[1]   command
    //argc[2]   dsk file
    //argc[3..n]    params / options

    //default options

    o->version = MSXDOS1;
    o->disk = single_sided;
    o->confirm = false;
    o->quiet = false;

    for (int i = 3; i < argc; i++) {

        if (*argv[i] == '-') {
            switch (*(argv[i] + 1) | 0x20) {
                case '2':
                    o->version = MSXDOS2;
                    break;
                case 'd':
                    o->disk = double_sided;
                    break;
                case 'y':
                    o->confirm = true;
                    break;
                case 'q':
                    o->quiet = true;

                    break;
            }
        }
    }

    return count;
}

struct file_entry *search_file(struct file_entry *files[], int count, char *file_name) {
    bool found = false;
    int i;

    //ignore directory portion
    char *name = strrchr(file_name, *path_separator);

    if (name) {
        file_name = name + 1;
    }

    for (i = 0; (i < count) && !found; i++) {
        if (strcasecmp((char *) get_filename_str(files[i]->filename, files[i]->ext), (char *) file_name) == 0) {
            found = true;
        }
    }
    if (found) {
        return files[i - 1];
    } else {

        return NULL;
    }
}

char *get_filename_str(byte *file, byte *ext) {

    int pos = 0;
    char *str = malloc(8 + 1 + 3 + 1); //[8]'.'[3]\0

    //copy filename (max. 8 chars)
    for (int i = 0; (i < 8) && (file[i] != 0x20); i++, pos++) {
        str[pos] = file[i];
    }

    //copy dot (.)
    if (ext[0] != 0x20) {
        str[pos++] = '.';
    }

    //copy ext (max. 3 chars)
    for (int i = 0; (i < 3) && (ext[i] != 0x20); i++, pos++) {
        str[pos] = ext[i];
    }

    //set end-of-string \0
    str[pos] = '\0';

    return str;
}

void set_filename_str(char *dosname, struct file_entry *file) {

    memset(file->filename, 0x20, 8); //space padding
    memset(file->ext, 0x20, 3);

    //ignore directory portion
    char *name = strrchr(dosname, *path_separator);

    if (name) {
        dosname = name + 1;
    }

    char *dot = memchr(dosname, '.', 9);
    if (dot) {

        *dot = '\0';
        memcpy(file->filename, dosname, dot - dosname);
        char *end = memchr(dot + 1, '\0', 4);
        memcpy(file->ext, dot + 1, end - dot);

    } else {

        char *end = memchr(dosname, '\0', 9);
        memcpy(file->filename, dosname, end - dosname);
    }

}

bool is_valid_83(char *filename) {

    //ignore directory portion
    char *name = strrchr(filename, *path_separator);

    if (name) {
        filename = name + 1;
    }

    char *exp = "^[!#$%&'()\\^`{}~@!a-z0-9_\x80-\xff-]\\{1,8\\}\\(\\.[!#$%&'()\\^`{}~@!a-z0-9_\x80-\xff-]\\{0,3\\}\\)\\{0,1\\}$";

    regex_t regex;
    regcomp(&regex, exp, REG_ICASE);

    return !regexec(&regex, filename, 0, NULL, 0);

}

void list_files(char *filename, char *filelist[], int filecount, struct dsk_options *o) {

    if (access(filename, F_OK)) {
        printf("Error: DSK file does not exist.\n\n");
        return;
    }

    int count = 0;		
    struct msx_disk dsk = read_dsk(filename);

    if (dsk.buffer == NULL) {
        printf("Error reading DSK file.\n\n");
        return;
    }

    printf("Volume name: %.*s\n\n", 8, dsk.buffer + 3);

    struct file_entry * files[get_unsigned_16bit(dsk.bpb->root_entries)];
    int no_of_files = get_files(files, dsk.directory);
	
	struct tm st;

    for (int i = 0; i < no_of_files; i++) {
        char *name = get_filename_str(files[i]->filename, files[i]->ext);

        if (multipattern_matches(filelist, filecount, name)) {

            count++;
			timestamp_to_tm(&st,files[i]);
            printf("%s%.*s\t%6d%s%s  %s\n", name, (int) (12 - strlen(name)), "           ", get_unsigned_32bit(files[i]->size),"        ", format_mod_date(&st),format_mod_time(&st));
        }

    }

    printf("\n%d files found.\n", count);
    printf("Total space: %d KBytes\n", get_unsigned_16bit(dsk.bpb->number_of_sectors) / dsk.bpb->sectors_per_cluster);
    int free_clusters[dsk.data_clusters];
    printf("Free space: %d KBytes\n\n", get_free_clusters(free_clusters, &dsk));
}

void delete_files(char *filename, char *filelist[], int filecount, struct dsk_options *o) {
    if (access(filename, F_OK)) {
        printf("DSK file does not exist.\n\n");
        return;
    }

    int count = 0;
    struct msx_disk dsk = read_dsk(filename);

    if (dsk.buffer == NULL) {
        printf("Error reading DSK file.\n\n");
        return;
    }

    struct file_entry * files[get_unsigned_16bit(dsk.bpb->root_entries)];

    int no_of_files = get_files(files, dsk.directory);

    for (int i = 0; i < no_of_files; i++) {
        char *name = get_filename_str(files[i]->filename, files[i]->ext);

        if (multipattern_matches(filelist, filecount, name)) {

            count++;
            printf("Deleting...\t%s\n", name);
            delete_file(&dsk, files[i], true);
        }
    }
}

void delete_file(struct msx_disk *dsk, struct file_entry *file, bool remove_from_dir) {

    if (!(file->attrib & 0x18)) {
        //process if not SUBDIR (0x10) or VOLUME NAME (0x08))
        int chain[((dsk->dt) == double_sided ? DS_SIZE : SS_SIZE) / (get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster)];
        int count = get_fat_chain(dsk->fat, chain, get_unsigned_16bit(file->start_cluster), 0);

        if (remove_from_dir) {
            //overwrite first character with 0xE5
            *file->filename = DEL_CHAR;
        }

        //wipe fat chain
        for (int i = 0; i < count; i++) {
            set_fat12_cluster(chain[i], 0, dsk->fat);
        }

    }

    write_dsk(dsk);

    return;
}

bool multipattern_matches(char *maskList[], int filecount, char *filename) {
    bool found = false;

    for (int i = 0; (i < filecount) && !found; i++) {

        found = pattern_matches(filename, maskList[i]);
    }

    return found;
}

void msx_disk_construct(struct msx_disk *dsk) {
    if (dsk->buffer) {

        dsk->bpb = get_bpb(dsk->buffer);
        dsk->fat = get_first_fat(dsk->buffer, dsk->bpb);
        dsk->fat2 = get_second_fat(dsk->buffer, dsk->bpb);
        dsk->directory = get_root_dir(dsk->buffer, dsk->bpb);
        dsk->data = get_data(dsk->buffer, dsk->bpb);
    }
}

void add_files(char *filename, char *filemask[], int maskcount, struct dsk_options *o) {

    if (access(filename, F_OK)) {
        //file do not exist, create it
        if (!create_dsk(filename, o)) {
            printf("Error creating DSK image.\n");
            return;
        }
    }

    //file exists, read it
    struct msx_disk dsk = read_dsk(filename);

    if (dsk.buffer == NULL) {
        //DSK reading was wrong
        printf("Error reading DSK image.\n");
        return;
    }

    for (int m = 0; m < maskcount; m++) {
        char *mask = NULL;
        char *dir = NULL;
        //extract the directory portion of file mask
        char *p = strrchr(filemask[m], *path_separator);

        if (p) { //mask includes a path
            *p = '\0'; //finalizes path as nul-terminated string
            mask = p + 1;
            dir = filemask[m];
        } else {
            //mask does NOT include a path
            mask = filemask[m];
            dir = ".";
        }

        DIR *d = NULL;

        d = opendir(dir);

        st_dirent *ent = NULL;

        while ((ent = readdir(d))) {
            if (ent) {
                if (pattern_matches(ent->d_name, mask)) {
                    printf("Adding %s...\t", ent->d_name);
                    char fullname[255];
                    strcpy(fullname, dir);
                    strcat(fullname, path_separator);
                    strcat(fullname, ent->d_name);
                    switch (add_file(&dsk, fullname, o)) {
                        case 0:
                            printf("Ok\n");
                            break;
                        case E_ADD_ROOT_DIR_FULL:
                            printf("Root directory is full. Program cannot continue.\n\n");
                            return;
                            break;
                        case E_ADD_ROOT_NO_FREE_SPACE:
                            printf("No enough free space.\n");
                            break;
                        case E_ADD_OPEN:
                            printf("Error opening %s.\n", ent->d_name);
                            break;
                        case E_ADD_LONG_NAME:
                            printf("Long name not supported.\n");

                            break;
                    }

                }

            }
        }
    }
    write_dsk(&dsk);

}

int add_file(struct msx_disk *dsk, char *filename, struct dsk_options *p) {

    if (!is_valid_83(filename)) {
        return E_ADD_LONG_NAME;
    }

    struct file_entry * files[get_unsigned_16bit(dsk->bpb->root_entries)];
    struct file_entry *dir_file = NULL;
    int free_clusters[dsk->data_clusters];

    //get size in clusters for the new file

    int bytes_per_cluster = get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster;
    int new_size_in_bytes = get_file_size(filename);
	int file_time = get_mod_time(filename);
	int file_date = get_mod_date(filename);
    int new_size_in_clusters = (new_size_in_bytes / bytes_per_cluster) + ((new_size_in_bytes % bytes_per_cluster) > 0);

    //get number of free clusters

    int free_clusters_count = get_free_clusters(free_clusters, dsk);

    //get directory
    //search to see if file exists

    int dir_count = get_files(files, dsk->directory);
    dir_file = search_file(files, dir_count, filename);

    if (dir_file) //file exists, take the dir entry
    {

        //get the current file's size and calculate
        //the difference of clusters
        int org_fat_chain[dsk->data_clusters];

        int org_clusters_no = get_fat_chain(dsk->fat, org_fat_chain,
                get_unsigned_16bit(dir_file->start_cluster), 0);

        if ((free_clusters_count + org_clusters_no) >= new_size_in_clusters) {
            //prepare for updating
            delete_file(dsk, dir_file, false); //delete fat chain but don't remove from dir
            free_clusters_count = get_free_clusters(free_clusters, dsk);

        } else {
            return E_ADD_ROOT_NO_FREE_SPACE;
        }

    } else {

        //add the file
        //in case of adding
        if (dir_count == get_unsigned_16bit(dsk->bpb->root_entries)) {
            return E_ADD_ROOT_DIR_FULL;
        }

        dir_file = get_free_entry(dsk);

    }

    if (dir_file) {
        if (free_clusters_count >= new_size_in_clusters) {

            //Finally add the file
            FILE *f = fopen(filename, "rb");

            //set first cluster

            set_unsigned_16bit(free_clusters[0], dir_file->start_cluster);

            for (int i = 0; i < new_size_in_clusters; i++) {

                fread(dsk->data + (free_clusters[i] - 2) * bytes_per_cluster, bytes_per_cluster, 1, f);

                set_fat12_cluster(free_clusters[i], 0xfff, dsk->fat);
                set_fat12_cluster(free_clusters[i], 0xfff, dsk->fat2);

                if (i > 0) {
                    set_fat12_cluster(free_clusters[i - 1], free_clusters[i], dsk->fat);
                    set_fat12_cluster(free_clusters[i - 1], free_clusters[i], dsk->fat2);
                }
            }

            //write name to directory
            set_filename_str(filename, dir_file);

            //write size to directory
            set_unsigned_32bit(new_size_in_bytes, dir_file->size);

			//write modified date to directory entry
			set_unsigned_16bit(file_date, dir_file->last_mod_date);

			//write modified time to directory entry
			set_unsigned_16bit(file_time, dir_file->last_mod_time);

            fclose(f);
        } else {
            //not free space for adding file
            return E_ADD_ROOT_NO_FREE_SPACE;
        }

    } else {
        //didn't found a free entry <-> Consistency error?

        return E_ADD_ROOT_DIR_FULL;

    }

    return 0;
}

struct file_entry *get_free_entry(struct msx_disk *dsk) {
    bool found = false;
    struct file_entry *result = NULL;

    int max_entries = get_unsigned_16bit(dsk->bpb->root_entries);
    for (int i = 0; (i < max_entries) && !found; i++) {
        if (*(dsk->directory + (i * sizeof (struct file_entry))) == 0) {
            result = (struct file_entry *) (dsk->directory + (i * sizeof (struct file_entry)));
            found = true;
        }
    }

    //if found, return the free entry
    if (!found) {
        for (int i = 0; (i < max_entries) && !found; i++) {
            if (*(dsk->directory + (i * sizeof (struct file_entry))) == DEL_CHAR) {

                *(dsk->directory + (i * sizeof (struct file_entry))) = 0;
                found = true;
                result = (struct file_entry *) (dsk->directory + (i * sizeof (struct file_entry)));
            }
        }
    }
    return result;
}

void extract_files(char *filename, char *filemask[], int maskcount, struct dsk_options *o) {
    if (access(filename, F_OK)) {
        printf("Error: DSK file does not exist.\n\n");
        return;
    }

    struct msx_disk dsk = read_dsk(filename);
    if (dsk.buffer == NULL) {
        printf("Error reading DSK file.\n\n");
        return;
    }
    struct file_entry * files[get_unsigned_16bit(dsk.bpb->root_entries)];
    char *dos_name;

    int filecount = get_files(files, dsk.directory);

    for (int i = 0; i < filecount; i++) {
        char *name = get_filename_str(files[i]->filename, files[i]->ext);
        if (multipattern_matches(filemask, maskcount, name)) {

            dos_name = get_filename_str(files[i]->filename, files[i]->ext);
            extract_file(&dsk, files[i], dos_name);
        }
    }

}

void debug_print_chain(int chain[], int count) {
    for (int i = 0; i < count; i++) {

        printf("%02x,", chain[i]);
    }
    printf("\n");
}

char *wildcard_to_regex(char *pattern) {

    if (pattern) {
        int len = strlen(pattern);

        char *regstr = malloc(200);

        int r = 0;
        regstr[r++] = '^';

        for (int i = 0; i < len; i++) {

            switch (*(pattern + i)) {
                case '*':
                    regstr[r++] = '.';
                    regstr[r++] = '*';
                    break;
                case '?':
                    regstr[r++] = '.';
                    break;
                case '.':
                    regstr[r++] = '\\';
                    regstr[r++] = '.';
                    regstr[r++] = '*';
                    break;
                default:
                    regstr[r++] = *(pattern + i);

            }
        }
        regstr[r] = '\0';

        return regstr;

    } else {

        return NULL;
    }

}

bool pattern_matches(char *filename, char *mask) {

    regex_t regex;
    regcomp(&regex, wildcard_to_regex(mask), REG_ICASE);

    return !regexec(&regex, filename, 0, NULL, 0);

}

/*
* Extracts a file to disk.
*
* struct msx_disk *dsk is a pointer to the DSK containing files
* struct file_entry *file is a pointer to the file inside the DSK image
* char *dosname is the name of the extracted file as written after extraction
*/
void extract_file(struct msx_disk *dsk, struct file_entry *file, char *dosname) {

    if (!(file->attrib & 0x18)) { //process if not SUBDIR (0x10) or VOLUME NAME (0x08))

  		//prepare the chain for maximum size in clusters (depending on the disk size)      
		int chain[((dsk->dt) == double_sided ? DS_SIZE : SS_SIZE) / (get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster)];

		//populate the array with the chain of clusters
        int count = get_fat_chain(dsk->fat, chain, get_unsigned_16bit(file->start_cluster), 0);

        int bytes_per_cluster = get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster;

        FILE *f = fopen(dosname, "wb"); //write file to disk

        if (f) {

            printf("%s .......", dosname);
            //write file
            if (get_unsigned_32bit(file->size) > 0) {
                for (int i = 0; i < count; i++) {
                    printf("\b\b\b\b.%3d%%", ((i + 1) * 100) / count);
                    int last_size = bytes_per_cluster;

                    if (i == count - 1) {
                        last_size = get_unsigned_32bit(file->size) % bytes_per_cluster;

                    }

                    fwrite(dsk->data + (chain[i] - 2) * bytes_per_cluster, (last_size) ? last_size : bytes_per_cluster, 1, f);

                }
            } else {

                printf("100%%");

            }

            printf("\n");
            fflush(f);
            fclose(f);

			//set date
			
			struct utimbuf nt;
			struct tm st;
			
			timestamp_to_tm(&st, file);

			nt.modtime = mktime(&st);
			nt.actime = nt.modtime;

			utime(dosname, &nt);

        } else {

            printf("Error opening: %s\n", dosname);
        }
    }
    return;
}

/*
   chain[] should be a array sized to the maximum number of cluster possible
 */
int get_fat_chain(byte *fat, int chain[], int cluster, int count) {

    //add cluster
    chain[count++] = cluster;

    int next_cluster = get_fat12_cluster(cluster, fat);

    if ((next_cluster > 0x001) && (next_cluster < 0xff0)) {

        count = get_fat_chain(fat, chain, next_cluster, count);

    }

    return count;

}

char *print_filename(struct file_entry *f) {
    char *name = malloc(8 + 1 + 3 + 1);

    memcpy(name, f->filename, 8);
    name[8] = '.';
    memcpy(name + 9, f->ext, 3);
    name[12] = '\0';

    return name;

}

int get_files(struct file_entry *files[], byte *directory) {

    struct file_entry *file;
    bool end = false;
    int ix = 0, count = 0;

    file = (struct file_entry *) directory;

    do {
        file = (struct file_entry *) (directory + ix);
        switch (*file->filename) {
            case 0:
                end = true;
                break;
            case 0x2e:
                break;
            case 0xe5:
                break;
            default:
                files[count++] = file;
                break;
        }
        ix += sizeof (struct file_entry);

    } while (!end);

    return count;

}

byte *get_vol_name(byte *buffer) {

    return ((struct boot_sector_dos1 *) buffer)->vol_name;
}

struct BPB *get_bpb(byte *buffer) {

    return &((struct boot_sector_dos1 *) buffer)->bpb;

}

int get_fat12_cluster(int cluster, byte *fat) {
    /*
       0    0       
       1    1.5 
       2    3   
       3    4.5
       4    6

       offset = cluster * 3 / 2

     */
    int offset = cluster * 3 / 2;

    if (cluster & 1) {
        //odd number
        return ((*(fat + offset) & 0xf0) >> 4) + (*(fat + offset + 1) << 4);

    } else {
        //even number

        return *(fat + offset) | ((*(fat + offset + 1) & 0x0f) << 8);
    }
}

void set_fat12_cluster(int cluster, int value, byte *fat) {

    int offset = cluster * 3 / 2;

    if (cluster & 1) {
        //odd number
        *(fat + offset) = (*(fat + offset) & 0x0f) + ((value << 4) & 0xf0);
        *(fat + offset + 1) = value >> 4;

    } else {
        //even number

        *(fat + offset) = value & 0xff;
        *(fat + offset + 1) = (*(fat + offset + 1) & 0xf0) | (value >> 8);
    }

}

byte *get_first_fat(byte *buffer, struct BPB *bpb) {

    int bytes = get_unsigned_16bit(bpb->bytes_per_sector);
    int reserved = get_unsigned_16bit(bpb->reserved_sectors);

    return buffer + (bytes * reserved);
}

byte *get_second_fat(byte *buffer, struct BPB *bpb) {

    if (bpb->number_of_fats > 1) {
        return get_first_fat(buffer, bpb) + get_unsigned_16bit(bpb->bytes_per_sector) * get_unsigned_16bit(bpb->sectors_per_fat);
    } else {

        return NULL;
    }
}

byte *get_root_dir(byte *buffer, struct BPB *bpb) {

    int bytes_per_sector = get_unsigned_16bit((byte *) bpb->bytes_per_sector);
    int reserved = get_unsigned_16bit((byte *) bpb->reserved_sectors);
    int num_fats = bpb->number_of_fats;
    int sectors_per_fat = get_unsigned_16bit((byte *) bpb->sectors_per_fat);

    return buffer + (reserved * bytes_per_sector) + (num_fats * sectors_per_fat * bytes_per_sector);
}

byte *get_data(byte *buffer, struct BPB *bpb) {
    int bytes_per_sector = get_unsigned_16bit(bpb->bytes_per_sector);
    int reserved = get_unsigned_16bit(bpb->reserved_sectors);
    int num_fats = bpb->number_of_fats;
    int sectors_per_fat = get_unsigned_16bit(bpb->sectors_per_fat);
    int root_entries = get_unsigned_16bit(bpb->root_entries);

    return buffer + (reserved * bytes_per_sector) + (num_fats * sectors_per_fat * bytes_per_sector) + (root_entries * sizeof (struct file_entry));

}

int get_free_clusters(int clusters[], struct msx_disk *dsk) {

    int count = 0;
    for (int i = 0; i < dsk->data_clusters; i++) {
        int cluster_data = get_fat12_cluster(i + 2, dsk->fat);
        if (cluster_data == 0) {

            clusters[count++] = i + 2;
        }
    }

    return count;
}

int get_unsigned_16bit(byte *p) {

    return *(p) + (*(p + 1) << 8);
}

void set_unsigned_16bit(int value, byte *p) {
    *p = value & 0xff;
    *(p + 1) = (value & 0xff00) >> 8;

    return;
}

int get_unsigned_32bit(byte *p) {

    return *(p) + (*(p + 1) << 8) + (*(p + 2) << 16) + (*(p + 3) * 0x24);
}

void set_unsigned_32bit(int value, byte *p) {
    *p = value & 0xff;
    *(p + 1) = (value & 0xff00) >> 8;
    *(p + 2) = (value & 0xff0000) >> 16;
    *(p + 3) = (value & 0xff000000) >> 24;

    return;
}

bool dumpBootSector(char *filename, struct dsk_options *o) {
    bool success = true;
    byte *buffer = malloc(SEC_SIZE);

    if (buffer != NULL) {
        FILE *inputFile = fopen(filename, "rb");
        if (inputFile) {
            int bytes = fread(buffer, 1, SEC_SIZE, inputFile);
            fclose(inputFile);
            printf("Bytes read: %d\n", bytes);
            if (bytes == SEC_SIZE) {
                int countCol = 0;
                for (int i = 0; i < SEC_SIZE; i++) {
                    printf("0x%02x", *(buffer + i));
                    if (i < SEC_SIZE - 1) {
                        printf(",");
                    }
                    if (countCol++ > 6) {
                        printf("\n");
                        countCol = 0;
                    }
                }
                printf("\n");
            } else {
                printf("Error reading boot sector.\n\n.");
                success = false;
            }


        } else {
            printf("File could not be opened!!\n");
            success = false;
        }
    } else {
        success = false;
    }

    free(buffer);

    return success;
}

bool write_boot(char *filename, struct dsk_options *o) {
    if (access(filename, F_OK)) {
        printf("Error: dsk image not found.\n\n");
        return false;

    }
	if (get_file_size(filename) > SS_SIZE)
	{
		o->disk = double_sided;
	} else
	{
		o->disk = single_sided;
	}
    struct msx_disk dsk = read_dsk(filename);

    write_boot_sector(dsk.buffer, o);

    return write_dsk(&dsk);
}

void write_boot_sector(byte *buffer, struct dsk_options *o) {
    byte *data;

    if (o->disk == single_sided && o->version == MSXDOS1) {
        data = DOS1_SD_BOOT;
    } else {
        if (o->disk == single_sided && o->version == MSXDOS2) {
            data = DOS2_SD_BOOT;
        } else {
            if (o->disk == double_sided && o->version == MSXDOS1) {
                data = DOS1_DD_BOOT;
            } else {

                data = DOS2_DD_BOOT;
            }
        }

    }
    memcpy(buffer, data, SEC_SIZE);

}

void write_dos2_serial(struct msx_disk *dsk) {

    struct boot_sector_dos2 *boot = (struct boot_sector_dos2*) dsk->buffer;
    set_unsigned_32bit((int) time(NULL), boot->serial);

}

bool create_dsk(char *filename, struct dsk_options *o) {
    bool success = true;
    struct msx_disk dsk;
    memset(dsk.filename, '\0', sizeof (dsk.filename));
    strcpy(dsk.filename, filename);

    dsk.dt = o->disk;
    dsk.buffer = get_buffer(o->disk);

    if (dsk.buffer == NULL) {
        printf("Error allocating memory!\n");
        success = false;
    } else {
        write_boot_sector(dsk.buffer, o);

        if (o->version == MSXDOS2) {
            write_dos2_serial(&dsk);
        }

        msx_disk_construct(&dsk);

        set_fat12_cluster(0, 0xf00 + dsk.bpb->media_descriptor, dsk.fat);
        set_fat12_cluster(1, 0xfff, dsk.fat);

        set_fat12_cluster(0, 0xf00 + dsk.bpb->media_descriptor, dsk.fat2);
        set_fat12_cluster(1, 0xfff, dsk.fat2);

        success = write_dsk(&dsk);
    }

    free(dsk.buffer);

    return success;
}

bool write_dsk(struct msx_disk *dsk) {

    FILE *outputFile;

    outputFile = fopen(dsk->filename, "wb");

    //if not successful return false

    if (outputFile == NULL) {

        return false;

    } else {
        fwrite(dsk->buffer, (dsk->dt == single_sided) ? SS_SIZE : DS_SIZE, 1, outputFile);

        //flush output file
        fflush(outputFile);
        fclose(outputFile);

        return true;
    }
}

struct msx_disk read_dsk(char *file_name) {
    FILE *f;
    int size;

    struct msx_disk db;

    memset(db.filename, '\0', sizeof (db));
    strcpy(db.filename, file_name);

    size = get_file_size(file_name);
    printf("Opening: %s\n\n", file_name);
    f = fopen(file_name, "rb");
    if (f) {
        db.dt = (size > SS_SIZE) ? double_sided : single_sided;

        byte *buffer = get_buffer(db.dt);

        int bytes = fread(buffer, 1, (db.dt == single_sided ? SS_SIZE : DS_SIZE), f);
        fclose(f);

        if (bytes) {
            db.buffer = buffer;
        } else {
            db.buffer = NULL;
        }

        msx_disk_construct(&db);

        if ((db.bpb->media_descriptor < 0xf8) || (db.bpb->media_descriptor > 0xf9)) {
            printf("Warning: file does not seem to be a valid MSX disk image.\n");
        }


        db.data_clusters = (int) (((db.dt == single_sided ? SS_SIZE : DS_SIZE) - (db.data - db.buffer)) / get_unsigned_16bit(db.bpb->bytes_per_sector)) / db.bpb->sectors_per_cluster;


    } else {

        db.buffer = NULL;
    }

    return db;
}

int get_file_size(char *file_name) {

    st_stat st;

    if (stat(file_name, &st) < 0) {
        return 0; //failed
    } else {

        return st.st_size;
		
    }

}
int get_mod_date(char *file_name)
{
	st_stat st;

	if (stat(file_name, &st)<0) {
		return 0; //failed
	} else {

		struct tm *t_info;
		t_info = localtime(&st.st_mtime);

		return (((t_info->tm_year -80) & 0x7f) << 9) + (((t_info->tm_mon+1) & 0x0f) << 5) + (t_info->tm_mday & 0x1f);
			//st.st_mtime; 
	}
}
int get_mod_time(char *file_name)
{
	st_stat st;

	if (stat(file_name, &st)<0) {
		return 0; //failed
	} else {

		struct tm *t_info;
		t_info = localtime(&st.st_mtime);

		return ((t_info->tm_hour & 0x1f) << 11) + (((t_info->tm_min) & 0x3f) << 5) + ((t_info->tm_sec /2) & 0x1f);
	}
}

void timestamp_to_tm(struct tm *st, struct file_entry *fe){
	
	int date = get_unsigned_16bit(fe->last_mod_date);
	
	st->tm_year =  80+((date & 0xfe00) >> 9);
	st->tm_mon = ((date & 0x01e0) >> 5)-1; 
	st->tm_mday = date & 0x001f;

	int t = get_unsigned_16bit(fe->last_mod_time);

	st->tm_hour = ((t & 0xf800) >> 11);
	st->tm_min = (t & 0x07e0) >> 5;   
	st->tm_sec = (t & 0x001f) * 2;

}

char * format_mod_date(struct tm *st)
{
	char * output = malloc(11);

	if (output != NULL)
	{

		/*int date = get_unsigned_16bit(den->last_mod_date);

		int year = 1980 +( (date & 0xfe00) >> 9);
		int month = (date & 0x01e0) >> 5;
		int day = date & 0x001f;*/

		sprintf(output,"%4d-%02d-%02d", 1900+st->tm_year, st->tm_mon+1, st->tm_mday);
		return output;
		
	} else {
		return NULL;
	}
}
char * format_mod_time(struct tm *st)
{
	char * output = malloc(9);

	if (output != NULL)
	{
		/*int ftime = get_unsigned_16bit(den->last_mod_time);

		int hour = (ftime & 0xf800) >> 11;
		int minutes = (ftime & 0x07e0) >> 5;   
		 //int secs = (ftime & 0x001f) * 2;
*/
		sprintf(output,"%02d:%02d",st->tm_hour,st->tm_min);  //not showing secs
		return output;
	} else
	{
		return NULL;
	}

}


byte *get_buffer(disk_type dt) {
    byte *buffer;

    switch (dt) {

        case single_sided:
            buffer = calloc(SS_SIZE, sizeof (byte));
            break;
        case double_sided:
            buffer = calloc(DS_SIZE, sizeof (byte));
            break;
        default:
            buffer = calloc(DS_SIZE, sizeof (byte));

            break;
    }

    return buffer;
}

bool ask_confirmation(struct dsk_options *o) {
    if (!o->confirm) {
        char response;

        printf("Are you sure? (y/N) ");
        scanf("%c", &response);

        if ((response | 0x20) == 'y') {
            return true;
        } else {
            return false;
        }
    } else {

        return true;
    }
}

void title(void) {
    time_t t;
    struct tm *ti;

    time(&t);
    ti = localtime(&t);

    printf("\n_/_/_/_/_/_/_/ %s %.1f JamSoft %d \\_\\_\\_\\_\\_\\_\\_\\_\n\n", APP_TITLE, APP_VER, ti->tm_year + 1900);

    return;
}

void usage(void) {

    printf("\nUsage:\n\n");
    printf("\tdskm <command> <path to dsk image> [args...]\n");
    printf("\n\tCommand list:\n");
    printf("\n");
    printf("\t\ta   add files to dsk file (create dsk image if it does not exist)\n");
    printf("\t\tl   list contents\n");
    printf("\t\tx   extract files from dsk image\n");
    printf("\t\td   delete files from dsk image\n");
    printf("\t\tu   undelete files (when possible)\n");
    printf("\t\tc   create an empty dsk image (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)\n");
    printf("\t\tm   write MSX-DOS boot sector (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)\n");
//    printf("\t\to   convert dsk format to double or single sided\n");
    printf("\t\tp   dump boot sector data in hexadecimal format\n");
    printf("\t\tn   change volume name\n");
    printf("\n");
    printf("\tOption list:\n");
    printf("\n");
    printf("\t\t-2  Uses MSX-DOS2 boot sector\n");
    printf("\t\t-d  Create double sided dsk file (720 KB size; by default it creates a 360 KB single sided dsk)\n");
    printf("\t\t-y  Assume YES to any question\n");
    printf("\t\t-q  Quiet mode. No messages shown\n");
    printf("\n");
    printf("\t\tNOTE: file arguments containing wildcards must be quote escaped on some Unix-alike systems.\n");
    printf("\t\tNOTE: subdirs not supported yet!\n");
    printf("\n");

    return;
}
