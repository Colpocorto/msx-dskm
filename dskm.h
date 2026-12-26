#if defined (__unix__) || defined (__APPLE__) || defined (__linux__) || defined (__gnu_linux__)
#include <utime.h>
#else
#include <sys/utime.h>
#endif

#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <regex.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>


#include <ctype.h>


/* POSIX wrapper for Windows */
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
#define stat(x,y) _stat(x,y)
#define strcasecmp(x,y) _strcasecmp(x,y)
#define utimbuf _utimbuf
#define utime(x,y) _utime(x,y)
#define REG_ICASE _REG_ICASE
#define REG_NOSUB _REG_NOSUB

typedef struct _dirent st_dirent;
typedef struct _stat st_stat;
#endif


/* define constants */
#define MAX_ARGS    112
#define DS_SIZE 737280
#define SS_SIZE 368640
#define SEC_SIZE 512
#define MAX_ROOT_ENTRIES 224
#define MAX_DATA_CLUSTERS 720
#define APP_VER "1.0.2"
#define APP_TITLE "DSKM - MSX disk image manipulator"
#define DEL_CHAR 0xe5
#define ATTR_RO	0x01
#define ATTR_HID	0x02
#define ATTR_SYS	0x04
#define ATTR_VOL	0x08

/* define error constants */
#define E_ADD_ROOT_DIR_FULL 0x80001000
#define E_ADD_ROOT_NO_FREE_SPACE 0x80001001
#define E_ADD_OPEN 0x80001002
#define E_ADD_LONG_NAME 0x80001003
#define E_ADD_FILE_NOT_FOUND 0x80001004
#define E_ADD_FILE_IS_IMAGE 0x80001005

typedef unsigned char byte;

/* Boot sector data definitions */
#include "DOS2_dd_boot_sector.h"
#include "DOS2_sd_boot_sector.h"
#include "DOS1_sd_boot_sector.h"
#include "DOS1_ss_boot_sector.h"

typedef enum {
	single_sided,
	double_sided
} disk_type;

typedef enum {
	MSXDOS1,
	MSXDOS2
} dos_version;

typedef struct dsk_options {
	dos_version version;
	disk_type disk;
	bool confirm;
	bool quiet;
} dsk_options_t;

typedef struct BPB {
	/* PBP DOS 2.0 members */
	byte bytes_per_sector[2];	/* bytes per logical sectors (512) */
	byte sectors_per_cluster;	/* logical sectors per cluster (2)) */
	byte reserved_sectors[2];	/* number of reserved sectors (1) */
	byte number_of_fats;		/* number of FATs (usually 2) (2)) */
	byte root_entries[2];		/* number of file or subdirs on the root dir (112)) */
	byte number_of_sectors[2];	/* total logical sectors */
	byte media_descriptor;		/* usually 0xf8 or 0xf9 */
	byte sectors_per_fat[2];

	/* PBP DOS 3.0 members */
	byte sectors_per_track[2];
	byte number_of_heads[2];
	byte hidden_sectors[2];
} BPB_t;

typedef struct msx_disk {
	char filename[255 * 2];	/* 255 + unicode 16 */
	BPB_t *bpb;
	disk_type dt;
	int data_clusters;
	byte *buffer;
	byte *fat;
	byte *fat2;
	byte *directory;
	byte *data;
} msx_disk_t;


typedef struct boot_sector_dos1 {
	byte jmp[3];
	byte OEM_name[8];
	BPB_t bpb;
	byte z80_boot_code[0x200 - 0x1e];
} boot_sector_dos1_t;

typedef struct boot_sector_dos2 {
	byte jmp[3];
	byte OEM_name[8];
	BPB_t bpb;
	byte jmp_boot_code[2];		/* should always be {0x18,0x10} */
	byte dos2_vol_signature[6];	/* should always be "VOL_ID" */
	byte undel_flag;
	byte serial[4];
	byte reserved[5];
	byte z80_boot_code[0x1fe - 0x30];
} boot_sector_dos2_t;

union boot_sector {
	boot_sector_dos1_t dos1;
	boot_sector_dos2_t dos2;
};

typedef struct file_entry {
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
} file_entry_t;


/* Function prototypes */

int				add_file(msx_disk_t *dsk, char *filename, dsk_options_t *p);
void 			add_files(char *filename, char *filemask[], int maskcount, dsk_options_t *o);
bool			ask_confirmation(dsk_options_t *o);
bool 			pattern_matches(char *filename, char *mask);
bool 			create_dsk(char *filename, dsk_options_t *o);
void 			debug_print_chain(int chain[], int count);
void 			delete_file(msx_disk_t *dsk, file_entry_t *file, bool remove_from_dir);
void 			delete_files(char *filename, char *filelist[], int filecount, dsk_options_t *o);
bool 			dumpBootSector(char *filename, dsk_options_t *o);
void 			extract_file(msx_disk_t *dsk, file_entry_t *file, char *dosname);
void 			format_mod_date(char *output, struct tm *st);
void 			format_mod_time(char *output, struct tm *st);
void 			extract_files(char *filename, char *filemask[], int filecount, dsk_options_t *o);
BPB_t			*get_bpb(byte *buffer);
byte 			*get_buffer(disk_type dt);
byte 			*get_data(byte *buffer, BPB_t *bpb);
int 			get_fat12_cluster(int cluster, byte *fat);
int 			get_fat_chain(byte *fat, int chain[], int cluster, int count, const int cluster_size);
int 			get_file_size(char *file_name);
void 			get_filename_str(byte *file, byte *ext, char *output);
int 			get_files(file_entry_t *files[], byte *directory, bool include_vol, int max_entries);
byte 			*get_first_fat(byte *buffer, BPB_t *bpb);
int 			get_free_clusters(int clusters[], msx_disk_t *dsk);
file_entry_t	*get_free_entry(msx_disk_t *dsk);
int 			get_mod_date(char *file_name);
int 			get_mod_time(char *file_name);
byte 			*get_root_dir(byte *buffer, BPB_t *bpb);
byte 			*get_second_fat(byte *buffer, BPB_t *bpb);
int 			get_unsigned_16bit(byte *p);
int 			get_unsigned_32bit(byte *p);
file_entry_t	*get_vol(msx_disk_t *dsk);
int 			get_vol_name(msx_disk_t *dsk, char *output);
byte 			*get_OEM_name(byte *buffer);
void 			change_vol_name(char *filename);
int				is_same_file(const char *archivename, const char *filename);
bool 			is_valid_83(char *filename);
void 			list_files(char *filename, char *filelist[], int filecount);
void 			msx_disk_construct(msx_disk_t *dsk);
bool 			multipattern_matches(char *maskList[], int filecount, char *filename);
void 			print_filename(file_entry_t *f, char *output);
int 			populate_file_args(char *argv[], int argc, char *fargs[]);
int				populate_option_args(char *argv[], int argc, dsk_options_t *o);
msx_disk_t		read_dsk(char *file_name);
file_entry_t	*search_file(file_entry_t *files[], int count, char *file_name);
void 			set_fat12_cluster(int cluster, int value, byte *fat, byte *fat2);
void 			set_filename_str(char *dosname, file_entry_t *file);
void 			set_unsigned_16bit(int value, byte *p);
void 			set_unsigned_32bit(int value, byte *p);
char 			*_strdup(const char *str1);
void 			timestamp_to_tm(struct tm *st, file_entry_t *fe);
void 			title(void);
void 			usage(void);
char 			*wildcard_to_regex(char *pattern);
bool 			write_boot(char *filename, dsk_options_t *o);
void 			write_boot_sector(byte *buffer, dsk_options_t *o);
void 			write_dos2_serial(msx_disk_t *dsk);
bool 			write_dsk(msx_disk_t *dsk);
void			write_vol_name(char *dosname, file_entry_t *file);

