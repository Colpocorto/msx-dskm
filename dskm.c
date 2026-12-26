/*
 * @Todo: implement undelete command
 * 
 * @Todo: implement quiet option 
 * 
 * @Todo: implement VOL deleting (via command or option)
 * 
 * @Todo: implement DSK type conversion
 *
 * @Todo: support subdirectories (v2.0)
 * 
 */


#include "dskm.h"


int main(int argc, char *argv[])
{
	dsk_options_t	opt;
	int				filecount;
	int				i;
	int				k;
	char			*fileList[MAX_ARGS];

	title();

	if (argc < 3)
	{
		usage();	/* no parameters given */
		return 0;
	}

	filecount = populate_file_args(argv, argc, fileList);

	populate_option_args(argv, argc, &opt);

	switch (*argv[1] | 0x20)
	{	/* force lower case */

		case 'a':
			printf("Warning: adding operation will overwrite existing files.\n");
			if (ask_confirmation(&opt))
			{
				if (filecount == 0)
				{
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
			if (ask_confirmation(&opt))
			{
				if (filecount == 0)
				{
					fileList[0] = "*.*";
					filecount++;
				}
				delete_files(argv[2], fileList, filecount, &opt);
			}
			else
			{
				printf("Operation aborted.\n\n");
			}

			break;
		case 'l':
			printf("List of files in dsk image:\n\n");
			if (filecount == 0)
			{
				fileList[0] = "*.*";
				filecount++;
			}
			list_files(argv[2], fileList, filecount);

			break;
		case 'm':
			printf("Writing boot sector... ");

			(write_boot(argv[2], &opt)) ? printf("Ok.\n\n") : printf("Failed!\n\n");
			break;
		case 'n':
			change_vol_name(argv[2]);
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
			if (ask_confirmation(&opt))
			{
				if (filecount == 0)
				{
					fileList[0] = "*.*";
					filecount++;
				}
				extract_files(argv[2], fileList, filecount, &opt);
			}

			break;

		/* hidden command for debugging */
		case 'g':
			printf("Match: %d\n\n", (int)is_valid_83(argv[2]));
			break;

		default:
			usage();

			break;
	}

		k = 0;
		for (i = 3; i < argc; i++)
		{
			if (*argv[i] != '-')
				free(fileList[k++]);
		}

	return 0;	/* exit with no errors */

}

int populate_file_args(char *argv[], int argc, char *fargs[])
{

	int count = 0;
	int i;

	/* argc[0]   executable path */
	/* argc[1]   command */
	/* argc[2]   dsk file */
	/* argc[3..n]    params / options */

	for (i = 3; i < argc; i++)
	{
		if (*argv[i] != '-')
		{
			fargs[count++] = _strdup(argv[i]);
			if (count > MAX_ARGS) {
				printf("Too many files. Last arguments not added to the file list\n.");
				break;
			}
		}
	}

	return count;

}

int populate_option_args(char *argv[], int argc, dsk_options_t *o)
{

	int count = 0;
	int i;

/*
	argc[0]   executable path
	argc[1]   command
	argc[2]   dsk file
	argc[3..n]    params / options

	default options
 */
	o->version = MSXDOS1;
	o->disk = single_sided;
	o->confirm = false;
	o->quiet = false;

	for (i = 3; i < argc; i++)
	{

		if (*argv[i] == '-')
		{
			switch (*(argv[i] + 1) | 0x20)
			{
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

file_entry_t *search_file(file_entry_t *files[], int count, char *file_name)
{
	bool found = false;
	int i;

	/* ignore directory portion */
	char *name = strrchr(file_name, *path_separator);

	if (name)
	{
		file_name = name + 1;
	}

	for (i = 0; (i < count) && !found; i++)
	{
		char name[13];
		get_filename_str(files[i]->filename, files[i]->ext, name);
		if (strcasecmp(name, (char *)file_name) == 0)
		{
			found = true;
		}
	}
	if (found)
	{
		return files[i - 1];
	}
	else
	{

		return NULL;
	}
}

void get_filename_str(byte *file, byte *ext, char *str)
{

	int pos = 0;
	int i;

	/* copy filename (max. 8 chars) */
	for (i = 0; (i < 8) && (file[i] != 0x20); i++, pos++)
	{
		str[pos] = file[i];
	}

	/* copy dot (.) */
	if (ext[0] != 0x20)
	{
		str[pos++] = '.';
	}

	/* copy ext (max. 3 chars) */
	for (i = 0; (i < 3) && (ext[i] != 0x20); i++, pos++)
	{
		str[pos] = ext[i];
	}

	/* set end-of-string \0 */
	str[pos] = '\0';
}
char *_strdup(const char *str1)
{
	size_t len = strlen(str1) + 1; /* save room for zero-termination */
    char *newstr = malloc(len);
    if (newstr != NULL)
        memcpy(newstr, str1, len);
    return newstr;
}

void write_vol_name(char *dosname, file_entry_t *file)
{
	int i = 0;

	memset(file->filename,0x20,8);
	memset(file->ext,0x20,3);

	while (dosname[i])
	{
		file->filename[i] = dosname[i];
		/* printf("dosname: %c\n",*dosname); */
		i++;
		
	}
	file->attrib = ATTR_VOL;


}
void set_filename_str(char *dosname, file_entry_t *file)
{
	char *name;
	char *dot;
	char *end;

	memset(file->filename, 0x20, 8);	/* space padding */
	memset(file->ext, 0x20, 3);

	/* ignore directory portion */
	name = strrchr(dosname, *path_separator);

	if (name)
	{
		dosname = name + 1;
	}

	dot = memchr(dosname, '.', 9);
	if (dot)
	{

		*dot = '\0';
		memcpy(file->filename, dosname, dot - dosname);
		end = memchr(dot + 1, '\0', 4);
		memcpy(file->ext, dot + 1, end - dot - 1);

	}
	else
	{

		end = memchr(dosname, '\0', 9);
		memcpy(file->filename, dosname, end - dosname);
	}

}

bool is_valid_83(char *filename)
{
	char *name;
	char *exp;
	regex_t regex;

	/* ignore directory portion */
	name = strrchr(filename, *path_separator);

	if (name)
	{
		filename = name + 1;
	}

	exp = "^[!#$%&'()\\^`{}~@!a-z0-9_\x80-\xff-]\\{1,8\\}\\(\\.[!#$%&'()\\^`{}~@!a-z0-9_\x80-\xff-]\\{0,3\\}\\)\\{0,1\\}$";

	regcomp(&regex, exp, REG_ICASE);

	return !regexec(&regex, filename, 0, NULL, 0);

}
void change_vol_name(char *filename)
{
	msx_disk_t dsk = read_dsk(filename);
	
	if (dsk.buffer == NULL)
	{
		printf("Error reading %s.\n", filename);
	}
	else
	{
		char new_name[8+3+1];
		char old_name[8+3+1];
		file_entry_t *vol = NULL;

		if (get_vol_name(&dsk, old_name))
		{
			printf("Volume name is: %s\n",old_name);
			vol = get_vol(&dsk);
		} else
		{
			vol = get_free_entry(&dsk);
		}

		if (vol==NULL)
		{
			printf("Not enough space in disk to store Volume name.\n");
			free(dsk.buffer);
			return;
		}

		printf("Please, enter the new volume name: ");
		fscanf(stdin,"%11s",new_name);
		printf("\n");
		write_vol_name(new_name,vol);
		write_dsk(&dsk);
		printf("Volume name was changed.\n");
		free(dsk.buffer);

	};
}

int get_vol_name(msx_disk_t *dsk, char *output)
{
	file_entry_t *vol = NULL;

	output[0] = '\0';

	vol = get_vol(dsk);
	
	if (vol)
	{
		sprintf(output, "%.11s",vol->filename);
	}

	return vol != NULL;
}

file_entry_t *get_vol(msx_disk_t *dsk)
{
	bool found = false;
	file_entry_t *result = NULL;
	int i;
	file_entry_t *files[MAX_ROOT_ENTRIES];
	int no_of_files;

	no_of_files = get_files(files, dsk->directory, true,
		get_unsigned_16bit(dsk->bpb->root_entries));

	for (i = 0; (i < no_of_files) && !found; i++)
	{
		if (files[i]->attrib & ATTR_VOL){
			result = files[i];
			found = true;
		}
	}
	return result;
}

void list_files(char *filename, char *filelist[], int filecount)
{
	int count;
	msx_disk_t dsk;
	char vol_name[8+3+1];
	file_entry_t *files[MAX_ROOT_ENTRIES];
	int no_of_files;
	int i;
	struct tm st;
	int free_clusters[MAX_DATA_CLUSTERS];

	count = 0;
	if (access(filename, F_OK))
	{
		printf("Error: DSK file does not exist.\n\n");
		return;
	}

	dsk = read_dsk(filename);

	if (dsk.buffer == NULL)
	{
		printf("Error reading DSK file.\n\n");
		return;
	}

	printf("OEM name: %.*s\n", 8, get_OEM_name(dsk.buffer));
	if (get_vol_name(&dsk, vol_name))
	{
		printf("Volume name: %s\n",vol_name);
	}
	printf("\n");

	no_of_files = get_files(files, dsk.directory, false,
		get_unsigned_16bit(dsk.bpb->root_entries));

	for (i = 0; i < no_of_files; i++)
	{
			char name[13];
			char mod_date[11];
			char mod_time[9];
			get_filename_str(files[i]->filename, files[i]->ext, name);
			
			if (multipattern_matches(filelist, filecount, name))
			{
				count++;
				timestamp_to_tm(&st, files[i]);
				format_mod_date(mod_date, &st);
				format_mod_time(mod_time, &st);
				printf("%s%.*s\t%6d%s%s  %s\n", name, (int)(12 - strlen(name)), "           ", get_unsigned_32bit(files[i]->size), "        ", mod_date, mod_time);
			}
	}

	printf("\n%d files found.\n", count);
	printf("Total space: %d KBytes\n", get_unsigned_16bit(dsk.bpb->number_of_sectors) / dsk.bpb->sectors_per_cluster);
	printf("Free space: %d KBytes\n\n", get_free_clusters(free_clusters, &dsk));
	free(dsk.buffer);
}

void delete_files(char *filename, char *filelist[], int filecount, dsk_options_t *o)
{
	int count;
	msx_disk_t dsk;
	file_entry_t *files[MAX_ROOT_ENTRIES];
	int no_of_files;
	int i;

	count = 0;
	if (access(filename, F_OK))
	{
		printf("DSK file does not exist.\n\n");
		return;
	}

	dsk = read_dsk(filename);

	if (dsk.buffer == NULL)
	{
		printf("Error reading DSK file.\n\n");
		return;
	}

	no_of_files = get_files(files, dsk.directory, false,
		get_unsigned_16bit(dsk.bpb->root_entries));

	for (i = 0; i < no_of_files; i++)
	{
		char name[13];
		get_filename_str(files[i]->filename, files[i]->ext, name);

		if (multipattern_matches(filelist, filecount, name))
		{

			count++;
			printf("Deleting...\t%s\n", name);
			delete_file(&dsk, files[i], true);
		}
	}
	free(dsk.buffer);
}

void delete_file(msx_disk_t *dsk, file_entry_t *file, bool remove_from_dir)
{

	if (!(file->attrib & 0x18))
	{
		/* process if not SUBDIR (0x10) or VOLUME NAME (0x08)) */
		int i;
		int count;
		int chain[MAX_DATA_CLUSTERS];

		count = get_fat_chain(dsk->fat, chain, get_unsigned_16bit(file->start_cluster), 0, 
			dsk->data_clusters);

		if (remove_from_dir)
		{
			/* overwrite first character with 0xE5 */
			*file->filename = DEL_CHAR;
		}

		/* wipe fat chain */
		for (i = 0; i < count; i++)
		{
			set_fat12_cluster(chain[i], 0, dsk->fat, dsk->fat2);
		}
	}

	write_dsk(dsk);

	return;
}

bool multipattern_matches(char *maskList[], int filecount, char *filename)
{
	bool found = false;
	int i;

	for (i = 0; (i < filecount) && !found; i++)
	{

		found = pattern_matches(filename, maskList[i]);
	}

	return found;
}

void msx_disk_construct(msx_disk_t *dsk)
{
	if (dsk->buffer)
	{

		dsk->bpb = get_bpb(dsk->buffer);
		dsk->fat = get_first_fat(dsk->buffer, dsk->bpb);
		dsk->fat2 = get_second_fat(dsk->buffer, dsk->bpb);
		dsk->directory = get_root_dir(dsk->buffer, dsk->bpb);
		dsk->data = get_data(dsk->buffer, dsk->bpb);
	}
}

void add_files(char *filename, char *filemask[], int maskcount, dsk_options_t *o)
{
	msx_disk_t dsk;
	int m;

	if (access(filename, F_OK))
	{
		/* file do not exist, create it */
		if (!create_dsk(filename, o))
		{
			printf("Error creating DSK image.\n");
			return;
		}
	}

	/* image exists, read it */
	dsk = read_dsk(filename);

	if (dsk.buffer == NULL)
	{
		/* DSK reading was wrong */
		printf("Error reading DSK image.\n");
		return;
	}

	for (m = 0; m < maskcount; m++)
	{
		char *mask = NULL;
		char *dir = NULL;
		char *p;
		DIR *d;
		st_dirent *ent;
		/* extract the directory portion of file mask */
		p = strrchr(filemask[m], *path_separator);

		if (p)
		{	/* mask includes a path */
			*p = '\0';	/* finalizes path as nul-terminated string */
			mask = p + 1;
			dir = filemask[m];
		}
		else
		{
			/* mask does NOT include a path */
			mask = filemask[m];
			dir = ".";
		}

		d = NULL;
		d = opendir(dir);

		/* if the directory actually exists */
		if (d)
		{

			ent = NULL;

			while ((ent = readdir(d)))
			{
				if (ent)
				{
					if (pattern_matches(ent->d_name, mask))
					{
						char fullname[255];
						printf("Adding %s...\t", ent->d_name);
						strcpy(fullname, dir);
						strcat(fullname, path_separator);
						strcat(fullname, ent->d_name);
						switch (add_file(&dsk, fullname, o))
						{
							case 0:
								printf("Ok\n");
								break;
							case E_ADD_ROOT_DIR_FULL:
								printf("Root directory is full. Program cannot continue.\n\n");
								closedir(d);
								free(dsk.buffer);
								return;
								break;
							case E_ADD_ROOT_NO_FREE_SPACE:
								printf("No enough free space.\n");
								break;
							case E_ADD_OPEN:
								printf("Error opening %s. (errno=%d)\n", ent->d_name, errno);
								break;
							case E_ADD_FILE_NOT_FOUND:
									printf("File not found.\n");
								break;
							case E_ADD_FILE_IS_IMAGE:
								printf("File is the disk image. Skipping...\n");
								break;
							case E_ADD_LONG_NAME:
								printf("Long name not supported.\n");
								break;
						}

					}

				}
			}
			closedir(d);
		}
		else 
		{
			printf("Error opening directory \"%s/\"\n", dir);
			printf("\nThe operation was cancelled.\n\n");
			free(dsk.buffer);
			return;	
		}
	}
	write_dsk(&dsk);
	free(dsk.buffer);

}
/*
	is_same_file: Check if the image and file added are the same so the image
	is skipped if matched by the wilcard

	input:
		char *imagename - the filename of the disk image file
		chat *filename  - the filename being added
	output:
		0: no the same file
		non-zero: same files

*/
int is_same_file(const char *imagename, const char *filename) {

	st_stat img_stat, file_stat;

	if (stat(imagename, &img_stat) != 0) {
		return 0; /* Return 0 (not the same) and set errno */
	}

	if (stat(filename, &file_stat) != 0) {
		return 0; /* Return 0 (not the same) and set errno */
	}

	return (img_stat.st_ino == file_stat.st_ino && img_stat.st_dev == file_stat.st_dev);
}

int add_file(msx_disk_t *dsk, char *filename, dsk_options_t*p)
{
	file_entry_t *files[MAX_ROOT_ENTRIES];
	file_entry_t *dir_file;
	int free_clusters[MAX_DATA_CLUSTERS];
	int bytes_per_cluster;
	int new_size_in_bytes;
	int file_time;
	int file_date;
	int new_size_in_clusters;
	int free_clusters_count;
	int dir_count;
	int org_fat_chain[MAX_DATA_CLUSTERS];
	int org_clusters_no;
	int i;

	/* reset errors */
	
	errno = 0;

	if (!is_valid_83(filename))
	{
		return E_ADD_LONG_NAME;
	}

	if (is_same_file(dsk->filename, filename)) {
		return E_ADD_FILE_IS_IMAGE;
	}
	/* After calling is_same_file it could happen that other errors have been triggered */

	switch (errno) {
		case ENOENT:
			return E_ADD_FILE_NOT_FOUND;
		case 0:	break;
		default:
			return E_ADD_OPEN;
	}

	dir_file = NULL;

	/* get size in clusters for the new file */

	bytes_per_cluster = get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster;
	new_size_in_bytes = get_file_size(filename);
	file_time = get_mod_time(filename);
	file_date = get_mod_date(filename);
	new_size_in_clusters = new_size_in_bytes ? (new_size_in_bytes / bytes_per_cluster) + ((new_size_in_bytes % bytes_per_cluster) > 0) : 0;
	
	/* get number of free clusters */
	
	free_clusters_count = get_free_clusters(free_clusters, dsk);
	
	/* get directory */
	/* search to see if file exists */

	dir_count = get_files(files, dsk->directory, false,
		get_unsigned_16bit(dsk->bpb->root_entries));
	dir_file = search_file(files, dir_count, filename);

	if (dir_file)	/* file exists, take the dir entry */
	{

		/* get the current file's size and calculate */
		/* the difference of clusters */
		org_clusters_no = get_fat_chain(dsk->fat, org_fat_chain,
			get_unsigned_16bit(dir_file->start_cluster), 0,
			dsk->data_clusters);

		/* Check whether the file size is zero, in such case
		   just set start cluster to zero
		*/
		if ((free_clusters_count + org_clusters_no) >= new_size_in_clusters)
		{
			/* prepare for updating */
			delete_file(dsk, dir_file, false);	/* delete fat chain but don't remove from dir */
			free_clusters_count = get_free_clusters(free_clusters, dsk);
		}
		else
		{
			return E_ADD_ROOT_NO_FREE_SPACE;
		}
		
	}
	else
	{
		
		/* add the file */
		/* in case of adding */
		dir_count = get_files(files, dsk->directory, true,
			get_unsigned_16bit(dsk->bpb->root_entries)); /* include VOLUME file if exists */
		
		if (dir_count == get_unsigned_16bit(dsk->bpb->root_entries))
		{
			return E_ADD_ROOT_DIR_FULL;
		}
		
		dir_file = get_free_entry(dsk);

	}
	
	if (dir_file)
	{
		/* if size is not zero... */
		if (new_size_in_clusters) 
		{
			if (free_clusters_count >= new_size_in_clusters)
			{
				
				/* Finally add the file */
				FILE *f = fopen(filename, "rb");
				if (f)
				{
					/* set first cluster */
					
					set_unsigned_16bit(free_clusters[0], dir_file->start_cluster);
					for (i = 0; i < new_size_in_clusters; i++)
					{

						fread(dsk->data + (free_clusters[i] - 2) * bytes_per_cluster, bytes_per_cluster, 1, f);
						
						if (ferror(f)) {
							return E_ADD_OPEN;
						}

						set_fat12_cluster(free_clusters[i], 0xfff, dsk->fat, dsk->fat2);

						if (i > 0)
						{
							set_fat12_cluster(free_clusters[i - 1], free_clusters[i], dsk->fat, dsk->fat2);
						}
					}
					
					fclose(f);

				} else
				{
					return E_ADD_OPEN;
				}
			}
			else
			{
				/* not free space for adding file */
				return E_ADD_ROOT_NO_FREE_SPACE;
			}
		} else
		{
			/* zero-size files set zero at start cluster */
			set_unsigned_16bit(0, dir_file->start_cluster);
		}

		for (i = 0; filename[i]; i++)
		{
			if (isalpha((byte)filename[i]))
				filename[i] = toupper(filename[i]);
		}
		set_filename_str(filename, dir_file);
		set_unsigned_32bit(new_size_in_bytes, dir_file->size);
		set_unsigned_16bit(file_date, dir_file->last_mod_date);
		set_unsigned_16bit(file_time, dir_file->last_mod_time);
	}
	else
	{
		/* didn't found a free entry <-> Consistency error? */

		return E_ADD_ROOT_DIR_FULL;

	}

	return 0;
}

file_entry_t *get_free_entry(msx_disk_t *dsk)
{
	bool found = false;
	file_entry_t *result = NULL;

	int max_entries = get_unsigned_16bit(dsk->bpb->root_entries);
	int i;
	for (i = 0; (i < max_entries) && !found; i++)
	{
		if (*(dsk->directory + (i * sizeof(file_entry_t))) == 0)
		{
			result = (file_entry_t *)(dsk->directory + (i * sizeof(file_entry_t)));
			found = true;
		}
	}

	/* if not found, try to recycle a deleted entry */

	if (!found)
	{
		for (i = 0; (i < max_entries) && !found; i++)
		{
			if (*(dsk->directory + (i * sizeof(file_entry_t))) == DEL_CHAR)
			{
				*(dsk->directory + (i * sizeof(file_entry_t))) = 0;
				found = true;
				result = (file_entry_t *)(dsk->directory + (i * sizeof(file_entry_t)));
			}
		}
	}
	return result;
}

void extract_files(char *filename, char *filemask[], int maskcount, dsk_options_t *o)
{
	msx_disk_t dsk;
	file_entry_t *files[MAX_ROOT_ENTRIES];
	int filecount;
	int i;

	if (access(filename, F_OK))
	{
		printf("Error: DSK file does not exist.\n\n");
		return;
	}

	dsk = read_dsk(filename);
	if (dsk.buffer == NULL)
	{
		printf("Error reading DSK file.\n\n");
		return;
	}
	filecount = get_files(files, dsk.directory, false,
		get_unsigned_16bit(dsk.bpb->root_entries));

	for (i = 0; i < filecount; i++)
	{
		char dos_name[13];
		get_filename_str(files[i]->filename, files[i]->ext, dos_name);
		if (multipattern_matches(filemask, maskcount, dos_name))
		{
			extract_file(&dsk, files[i], dos_name);
		}
	}
	free(dsk.buffer);
}

void debug_print_chain(int chain[], int count)
{
	int i;
	for (i = 0; i < count; i++)
	{

		printf("%02x,", chain[i]);
	}
	printf("\n");
}

char *wildcard_to_regex(char *pattern)
{
	size_t len;
	size_t capacity;
	size_t r;
	size_t i;
	size_t pattern_len;
	bool optional_extension;
	char *regstr;

	if (pattern == NULL)
	{
		return NULL;
	}

	len = strlen(pattern);
	if (len > (((size_t)-1) - 16) / 5)
	{
		return NULL;
	}

	capacity = (len * 5) + 16;
	regstr = malloc(capacity);
	if (regstr == NULL)
	{
		return NULL;
	}

	r = 0;
	regstr[r++] = '^';

	/* DOS *.* selects files with or without an extension. */
	if (strcmp(pattern, "*.*") == 0)
	{
		regstr[r++] = '.';
		regstr[r++] = '*';
	}
	else
	{
		optional_extension = len >= 2 &&
			pattern[len - 2] == '.' && pattern[len - 1] == '*';
		pattern_len = optional_extension ? len - 2 : len;
		for (i = 0; i < pattern_len; i++)
		{
			switch (pattern[i])
			{
			case '*':
				regstr[r++] = '[';
				regstr[r++] = '^';
				regstr[r++] = '.';
				regstr[r++] = ']';
				regstr[r++] = '*';
				break;
			case '?':
				regstr[r++] = '[';
				regstr[r++] = '^';
				regstr[r++] = '.';
				regstr[r++] = ']';
				break;
			case '.':
				regstr[r++] = '\\';
				regstr[r++] = '.';
				break;
			case '\\':
			case '^':
			case '$':
			case '|':
			case '(':
			case ')':
			case '[':
			case ']':
			case '{':
			case '}':
			case '+':
				regstr[r++] = '\\';
				regstr[r++] = pattern[i];
				break;
			default:
				regstr[r++] = pattern[i];
				break;
			}
		}
		if (optional_extension)
		{
			regstr[r++] = '\\';
			regstr[r++] = '.';
			regstr[r++] = '?';
			regstr[r++] = '[';
			regstr[r++] = '^';
			regstr[r++] = '.';
			regstr[r++] = ']';
			regstr[r++] = '*';
		}
	}

	regstr[r++] = '$';
	regstr[r] = '\0';
	return regstr;
}

bool pattern_matches(char *filename, char *mask)
{
	char *pattern;
	char error_message[256];
	int error_code;
	int match_result;
	regex_t regex;

	pattern = wildcard_to_regex(mask);
	if (pattern == NULL)
	{
		fprintf(stderr, "Error creating regex for wildcard pattern.\n");
		return false;
	}

	error_code = regcomp(&regex, pattern, REG_EXTENDED | REG_ICASE);
	free(pattern);
	if (error_code != 0)
	{
		regerror(error_code, &regex, error_message, sizeof(error_message));
		fprintf(stderr, "Error compiling wildcard pattern \"%s\": %s\n", mask, error_message);
		return false;
	}

	match_result = regexec(&regex, filename, 0, NULL, 0);
	if (match_result != 0 && match_result != REG_NOMATCH)
	{
		regerror(match_result, &regex, error_message, sizeof(error_message));
		regfree(&regex);
		fprintf(stderr, "Error matching wildcard pattern \"%s\": %s\n", mask, error_message);
		return false;
	}

	regfree(&regex);
	return match_result == 0;

}

/*
 * Extracts a file to disk.
 *
 * msx_disk_t *dsk is a pointer to the DSK containing files
 * file_entry_t *file is a pointer to the file inside the DSK image
 * char *dosname is the name of the extracted file as written after extraction
 */
void extract_file(msx_disk_t *dsk, file_entry_t *file, char *dosname)
{
	int chain[MAX_DATA_CLUSTERS];
	int count;
	int bytes_per_cluster;
	FILE *f;
	int i;
	int last_size;
	struct utimbuf nt;
	struct tm st;

	if (!(file->attrib & 0x18))
	{	/* process if not SUBDIR (0x10) or VOLUME NAME (0x08)) */

		/* prepare the chain for maximum size in clusters (depending on the disk size)      */
		/* populate the array with the chain of clusters */
		count = get_fat_chain(dsk->fat, chain,
			get_unsigned_16bit(file->start_cluster), 0,
			dsk->data_clusters);

		bytes_per_cluster = get_unsigned_16bit(dsk->bpb->bytes_per_sector) * dsk->bpb->sectors_per_cluster;

		f = fopen(dosname, "wb");	/* write file to disk */

		if (f)
		{

			printf("%s .......", dosname);
			/* write file */
			if (get_unsigned_32bit(file->size) > 0)
			{
				for (i = 0; i < count; i++)
				{
					printf("\b\b\b\b.%3d%%", ((i + 1) * 100) / count);
					last_size = bytes_per_cluster;

					if (i == count - 1)
					{
						last_size = get_unsigned_32bit(file->size) % bytes_per_cluster;

					}

					fwrite(dsk->data + (chain[i] - 2) * bytes_per_cluster, (last_size) ? last_size : bytes_per_cluster, 1, f);

				}
			}
			else
			{

				printf("100%%");

			}

			printf("\n");
			fflush(f);
			fclose(f);

			/* set date */

			timestamp_to_tm(&st, file);

			nt.modtime = mktime(&st);
			nt.actime = nt.modtime;

			utime(dosname, &nt);

		}
		else
		{

			printf("Error opening: %s\n", dosname);
		}
	}
	return;
}

/*
   chain[] should be a array sized to the maximum number of cluster possible
 */
int get_fat_chain(byte *fat, int chain[], int cluster, int count, const int clusters_size)
{
	int next_cluster;
	int i;

	/* Mininum cluster should be 2 */
	if ( (cluster < 2) || (cluster > clusters_size + 1))
	{
		return count;
	}

	/* 
		Initialize the chain during the first invocation to prevent
		garbage
	*/
	if (count==0) {
		for (i=0;i<clusters_size;i++)
		{
			chain[i] = 0;
		}
	}
	/* 
		check if already in the chain to prevent cycles
	*/
	for (i=0;i<count;i++)
	{
		if (chain[i] == cluster) 
		{
			return count;
		}
	}
	/* add cluster */
	chain[count++] = cluster;


	/* 
		Maximum expected value is data_clusters + 1
		Reaching data_clusters means a malformed or corrupted
		FAT
	*/
/* 	if (count == clusters_size)
	{
		return count;
	}
 */
	next_cluster = get_fat12_cluster(cluster, fat);

	if ((next_cluster > 0x001) && (next_cluster < 0xff0))
	{

		count = get_fat_chain(fat, chain, next_cluster, count, clusters_size);

	}

	return count;

}

void print_filename(file_entry_t *f, char *name)
{
	memcpy(name, f->filename, 8);
	name[8] = '.';
	memcpy(name + 9, f->ext, 3);
	name[12] = '\0';
}
/*
	get_files()  Populates a file_entry_t array with all files
	in the directory.

	Input:
		*files[]    : array to be populated with dir entries
		*directory  : a pointer to the file directory in the disk image
		include_vol : whether the VOLUME entry is included or not
*/
int get_files(file_entry_t *files[], byte *directory, bool include_vol, int max_entries)
{

	file_entry_t *file;
	bool end = false;
	int i=0, ix = 0, count = 0;

	if (max_entries > MAX_ROOT_ENTRIES)
	{
		max_entries = MAX_ROOT_ENTRIES;
	}

	while (!end && i < max_entries)
	{
		file = (file_entry_t *)(directory + ix);
		
		/* check if file is VOL name */
		if ((!(file->attrib & ATTR_VOL)) || include_vol)
		{
			switch (*file->filename)
			{
				case 0:
					end = true;
					break;
				case '.':	/* skip if self directory */
					break;
				case DEL_CHAR:	/* skip if a deleted entry */
					break;
				default:
					files[count++] = file;
					break;
			}
		}
		ix += sizeof(file_entry_t);
		i++;
	}

	return count;

}

byte *get_OEM_name(byte *buffer)
{

	return ((boot_sector_dos1_t *)buffer)->OEM_name;
}

BPB_t *get_bpb(byte *buffer)
{

	return &((boot_sector_dos1_t *)buffer)->bpb;

}


/*
	get_fat12_cluster returns the value of the cluster in the FAT12 table.

	This function extract the actual value of the entry encoded as 12 bits
	in the table.

	Input: int cluster - the index number in the FAT12 table (starting from 2)
	       byte *fat - pointer to the FAT12 table

	Output: int - the cluster pointed by the entry in the table whose index is the
		    cluster input param.

*/
int get_fat12_cluster(int cluster, byte *fat)
{
	/*
	   0    0       
	   1    1.5 
	   2    3   
	   3    4.5
	   4    6

	   offset = cluster * 3 / 2

	 */
	int offset = cluster * 3 / 2;

	if (cluster & 1)
	{
		/* odd number */
		return ((*(fat + offset) & 0xf0) >> 4) + (*(fat + offset + 1) << 4);

	}
	else
	{
		/* even number */

		return *(fat + offset) | ((*(fat + offset + 1) & 0x0f) << 8);
	}
}

/*
	set_fat12_cluster rsets the value of the cluster in the FAT12 table.

	This function sets the actual value of the entry encoded as 12 bits
	in the table by calculating the offset in the table.

	Writing to secondary FAT12 table is skipped if the pointer is NULL

	Input: 	int cluster - the index number in the FAT12 table (starting from 2)
			int value - the number of cluster written in the FAT12 entry
	       	byte *fat - pointer to the pprimary FAT12 table
			byte *fat2 - pointer to the secondary FAT12 table

	Output: none
*/
void set_fat12_cluster(int cluster, int value, byte *fat, byte *fat2)
{

	int offset = cluster * 3 / 2;

	/* isolate the lowest bit to determine if it's odd or even */
	if (cluster & 1)
	{
		/* odd number */
		*(fat + offset) = (*(fat + offset) & 0x0f) + ((value << 4) & 0xf0);
		*(fat + offset + 1) = value >> 4;

	}
	else
	{
		/* even number */

		*(fat + offset) = value & 0xff;
		*(fat + offset + 1) = (*(fat + offset + 1) & 0xf0) | (value >> 8);
	}

	if (fat2 != NULL)
	{
		/* write to secondary FAT12 table */
		set_fat12_cluster(cluster, value, fat2, NULL);
	}	
}

/* 
	get_first_Fat calculates and returns the pointer to the primary FAT

	Input: byte *buffer - pointer to the DSK image
	       BPB_t *bpb - pointer to the BPB structure in the DSK image
	Output: byte * - pointer to the first FAT table in the DSK image
*/
byte *get_first_fat(byte *buffer, BPB_t *bpb)
{

	int bytes = get_unsigned_16bit(bpb->bytes_per_sector);
	int reserved = get_unsigned_16bit(bpb->reserved_sectors);

	return buffer + (bytes * reserved);
}
/* 
	get_second_fat calculates and returns the pointer to the secondary FAT

	Input: byte *buffer - pointer to the DSK image
	       BPB_t *bpb - pointer to the BPB structure in the DSK image
	Output: byte * - pointer to the second FAT table in the DSK image
*/
byte *get_second_fat(byte *buffer, BPB_t *bpb)
{

	if (bpb->number_of_fats > 1)
	{
		return get_first_fat(buffer, bpb) + get_unsigned_16bit(bpb->bytes_per_sector) * get_unsigned_16bit(bpb->sectors_per_fat);
	}
	else
	{

		return NULL;
	}
}

byte *get_root_dir(byte *buffer, BPB_t *bpb)
{

	int bytes_per_sector = get_unsigned_16bit((byte *)bpb->bytes_per_sector);
	int reserved = get_unsigned_16bit((byte *)bpb->reserved_sectors);
	int num_fats = bpb->number_of_fats;
	int sectors_per_fat = get_unsigned_16bit((byte *)bpb->sectors_per_fat);

	return buffer + (reserved * bytes_per_sector) + (num_fats * sectors_per_fat * bytes_per_sector);
}

byte *get_data(byte *buffer, BPB_t *bpb)
{
	int bytes_per_sector = get_unsigned_16bit(bpb->bytes_per_sector);
	int reserved = get_unsigned_16bit(bpb->reserved_sectors);
	int num_fats = bpb->number_of_fats;
	int sectors_per_fat = get_unsigned_16bit(bpb->sectors_per_fat);
	int root_entries = get_unsigned_16bit(bpb->root_entries);

	return buffer + (reserved * bytes_per_sector) + (num_fats * sectors_per_fat * bytes_per_sector) + (root_entries * sizeof(file_entry_t));

}

int get_free_clusters(int clusters[], msx_disk_t *dsk)
{

	int count = 0;
	int i;
	for (i = 0; i < dsk->data_clusters; i++)
	{
		int cluster_data = get_fat12_cluster(i + 2, dsk->fat);
		if (cluster_data == 0)
		{

			clusters[count++] = i + 2;
		}
	}

	return count;
}

int get_unsigned_16bit(byte *p)
{

	return *(p) + (*(p + 1) << 8);
}

void set_unsigned_16bit(int value, byte *p)
{
	*p = value & 0xff;
	*(p + 1) = (value & 0xff00) >> 8;

	return;
}

int get_unsigned_32bit(byte *p)
{

	return *(p) + (*(p + 1) << 8) + (*(p + 2) << 16) + (*(p + 3) << 24);
}

void set_unsigned_32bit(int value, byte *p)
{
	*p = value & 0xff;
	*(p + 1) = (value & 0xff00) >> 8;
	*(p + 2) = (value & 0xff0000) >> 16;
	*(p + 3) = (value & 0xff000000) >> 24;

	return;
}

bool dumpBootSector(char *filename, dsk_options_t *o)
{
	bool success = true;
	byte *buffer = malloc(SEC_SIZE);

	if (buffer != NULL)
	{
		FILE *inputFile = fopen(filename, "rb");
		if (inputFile)
		{
			int bytes = fread(buffer, 1, SEC_SIZE, inputFile);
			fclose(inputFile);
			printf("Bytes read: %d\n", bytes);
			if (bytes == SEC_SIZE)
			{
				int countCol = 0;
				int i;
				for (i = 0; i < SEC_SIZE; i++)
				{
					printf("0x%02x", *(buffer + i));
					if (i < SEC_SIZE - 1)
					{
						printf(",");
					}
					if (countCol++ > 6)
					{
						printf("\n");
						countCol = 0;
					}
				}
				printf("\n");
			}
			else
			{
				printf("Error reading boot sector.\n\n.");
				success = false;
			}

		}
		else
		{
			printf("File could not be opened!!\n");
			success = false;
		}
	}
	else
	{
		success = false;
	}

	free(buffer);

	return success;
}

bool write_boot(char *filename, dsk_options_t *o)
{
	msx_disk_t dsk;
	bool success;

	if (access(filename, F_OK))
	{
		printf("Error: dsk image not found.\n\n");
		return false;

	}
	if (get_file_size(filename) > SS_SIZE)
	{
		o->disk = double_sided;
	}
	else
	{
		o->disk = single_sided;
	}
	dsk = read_dsk(filename);

	write_boot_sector(dsk.buffer, o);

	success = write_dsk(&dsk);
	free(dsk.buffer);
	return success;
}

void write_boot_sector(byte *buffer, dsk_options_t *o)
{
	byte *data;

	if (o->disk == single_sided && o->version == MSXDOS1)
	{
		data = DOS1_SD_BOOT;
	}
	else
	{
		if (o->disk == single_sided && o->version == MSXDOS2)
		{
			data = DOS2_SD_BOOT;
		}
		else
		{
			if (o->disk == double_sided && o->version == MSXDOS1)
			{
				data = DOS1_SS_BOOT;
			}
			else
			{

				data = DOS2_DD_BOOT;
			}
		}

	}
	memcpy(buffer, data, SEC_SIZE);

}

void write_dos2_serial(msx_disk_t *dsk)
{

	boot_sector_dos2_t *boot = (boot_sector_dos2_t *)dsk->buffer;
	set_unsigned_32bit((int)time(NULL), boot->serial);

}

bool create_dsk(char *filename, dsk_options_t *o)
{
	bool success = true;
	msx_disk_t dsk;
	memset(dsk.filename, '\0', sizeof(dsk.filename));
	strcpy(dsk.filename, filename);

	dsk.dt = o->disk;
	dsk.buffer = get_buffer(o->disk);

	if (dsk.buffer == NULL)
	{
		printf("Error allocating memory!\n");
		success = false;
	}
	else
	{
		write_boot_sector(dsk.buffer, o);

		if (o->version == MSXDOS2)
		{
			write_dos2_serial(&dsk);
		}

		msx_disk_construct(&dsk);

		set_fat12_cluster(0, 0xf00 + dsk.bpb->media_descriptor, dsk.fat, dsk.fat2);
		set_fat12_cluster(1, 0xfff, dsk.fat, dsk.fat2);

		success = write_dsk(&dsk);
	}

	free(dsk.buffer);

	return success;
}

bool write_dsk(msx_disk_t *dsk)
{

	FILE *outputFile;

	outputFile = fopen(dsk->filename, "wb");

	/* if not successful return false */

	if (outputFile == NULL)
	{
		return false;
		
	}
	else
	{
		if
			(fwrite(dsk->buffer, 1, (dsk->dt == single_sided) ? SS_SIZE : DS_SIZE, outputFile)
			 != 
			((dsk->dt == single_sided) ? SS_SIZE : DS_SIZE)
			) 
			{
				fclose(outputFile);
				return false;
			}

		/* flush and close output file */

		return !fclose(outputFile);
	}
}

msx_disk_t read_dsk(char *file_name)
{
	FILE *f;
	int size;
	byte *buffer;
	int bytes;

	msx_disk_t db;

	memset(db.filename, '\0', sizeof(db));
	strcpy(db.filename, file_name);

	size = get_file_size(file_name);
	printf("Opening: %s\n\n", file_name);
	f = fopen(file_name, "rb");
	if (f)
	{
		db.dt = (size > SS_SIZE) ? double_sided : single_sided;

		buffer = get_buffer(db.dt);

		bytes = fread(buffer, 1, (db.dt == single_sided ? SS_SIZE : DS_SIZE), f);
		fclose(f);

		if (bytes)
		{
			db.buffer = buffer;
		}
		else
		{
			free(buffer);
			db.buffer = NULL;
			return db;
		}

		msx_disk_construct(&db);

		if ((db.bpb->media_descriptor < 0xf8) || (db.bpb->media_descriptor > 0xf9))
		{
			printf("Warning: file does not seem to be a valid MSX disk image.\n");
		}

		db.data_clusters = (int)(((db.dt == single_sided ? SS_SIZE : DS_SIZE) - (db.data - db.buffer)) / get_unsigned_16bit(db.bpb->bytes_per_sector)) / db.bpb->sectors_per_cluster;

	}
	else
	{

		db.buffer = NULL;
	}

	return db;
}

int get_file_size(char *file_name)
{

	st_stat st;

	if (stat(file_name, &st) < 0)
	{
		return 0;	/* failed */
	}
	else
	{

		return st.st_size;

	}

}
int get_mod_date(char *file_name)
{
	st_stat st;

	if (stat(file_name, &st) < 0)
	{
		return 0;	/* failed */
	}
	else
	{

		struct tm *t_info;
		t_info = localtime(&st.st_mtime);

		return (((t_info->tm_year - 80) & 0x7f) << 9) + (((t_info->tm_mon + 1) & 0x0f) << 5) + (t_info->tm_mday & 0x1f);
		/* st.st_mtime; */
	}
}
int get_mod_time(char *file_name)
{
	st_stat st;

	if (stat(file_name, &st) < 0)
	{
		return 0;	/* failed */
	}
	else
	{

		struct tm *t_info;
		t_info = localtime(&st.st_mtime);

		return ((t_info->tm_hour & 0x1f) << 11) + (((t_info->tm_min) & 0x3f) << 5) + ((t_info->tm_sec / 2) & 0x1f);
	}
}

void timestamp_to_tm(struct tm *st, file_entry_t *fe)
{
	int date = get_unsigned_16bit(fe->last_mod_date);
	int t;

	st->tm_year = 80 + ((date & 0xfe00) >> 9);
	st->tm_mon = ((date & 0x01e0) >> 5) - 1;
	st->tm_mday = date & 0x001f;

	t = get_unsigned_16bit(fe->last_mod_time);

	st->tm_hour = ((t & 0xf800) >> 11);
	st->tm_min = (t & 0x07e0) >> 5;
	st->tm_sec = (t & 0x001f) * 2;

}

void format_mod_date(char *output, struct tm *st)
{
	sprintf(output, "%4d-%02d-%02d", 1900 + st->tm_year, st->tm_mon + 1, st->tm_mday);
}
void format_mod_time(char *output, struct tm *st)
{
	sprintf(output, "%02d:%02d", st->tm_hour, st->tm_min);	/* not showing secs */
}

byte *get_buffer(disk_type dt)
{
	byte *buffer;

	switch (dt)
	{

		case single_sided:
			buffer = calloc(SS_SIZE, sizeof(byte));
			break;
		case double_sided:
			buffer = calloc(DS_SIZE, sizeof(byte));
			break;
		default:
			buffer = calloc(DS_SIZE, sizeof(byte));

			break;
	}

	return buffer;
}

bool ask_confirmation(dsk_options_t *o)
{
	if (!o->confirm)
	{
		char response;

		printf("Are you sure? (y/N) ");
		scanf("%c", &response);

		if ((response | 0x20) == 'y')
		{
			return true;
		}
		else
		{
			return false;
		}
	}
	else
	{

		return true;
	}
}

void title(void)
{
	time_t t;
	struct tm *ti;

	time(&t);
	ti = localtime(&t);

	printf("\n_/_/_/_/_/_/_/ %s %s JamSoft 2019-%d \\_\\_\\_\\_\\_\\_\\_\\_\n\n", APP_TITLE, APP_VER, ti->tm_year + 1900);

	return;
}

void usage(void)
{

	printf("\nUsage:\n\n");
	printf("\tdskm <command> <path to dsk image> [args...]\n");
	printf("\n\tCommand list:\n");
	printf("\n");
	printf("\t\ta   add files to dsk file (create dsk image if it does not exist)\n");
	printf("\t\tl   list contents\n");
	printf("\t\tx   extract files from dsk image\n");
	printf("\t\td   delete files from dsk image\n");
/*    printf("\t\tu   undelete files (when possible)\n"); */
	printf("\t\tc   create an empty dsk image (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)\n");
	printf("\t\tm   write MSX-DOS boot sector (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)\n");
/*    printf("\t\to   convert dsk format to double or single sided\n"); */
	printf("\t\tp   dump boot sector data in hexadecimal format\n");
	printf("\t\tn   change volume name\n");
	printf("\n");
	printf("\tOption list:\n");
	printf("\n");
	printf("\t\t-2  Uses MSX-DOS2 boot sector\n");
	printf("\t\t-d  Create double sided dsk file (720 KB size; by default it creates a 360 KB single sided dsk)\n");
	printf("\t\t-y  Assume YES to any question\n");
/*    printf("\t\t-q  Quiet mode. No messages shown\n"); */
	printf("\n");
	printf("\t\tNOTE: file arguments containing wildcards must be quote escaped on some Unix-like systems.\n");
	printf("\t\tNOTE: subdirs not supported yet!\n");
	printf("\n");

	return;
}
