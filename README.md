# DSKM - MSX Disk Image Manager

DSKM is a simple, lightweight, command-line oriented program to view, create and manipulate FAT12 disk images focused on the MSX system.

## Description

DSKM allows creating disk image files to use in conjunction with an disk-equipped MSX computer or MSX emulators. The supported format consists of raw (no header or structured data) logical sector dumps from 2DD (720KB) and 1DD (360KB) floppy disk. As for now, MSX hard drives dumps are not supported.

In other words, this is a program to manage .DSK files using the FAT12 file system. It is of no use for disks that aren't structured as a FAT12 file system (i.e. those disks that do not allow using "dir" or "FILES" commands).

The program is intended to be used at the command line of POSIX-compatible operating systems such as Linux or MacOS, although it can also be compiled on Windows using the correct tools. Specific flags allow the tool to run unattended so it can be inserted into other toolchains. Most command-line options are inspired by archiving tools such as ARJ, RAR or 7-zip.

DSKM can create an empty .DSK file (including proper boot sectors for both MSX-DOS1 and MSX-DOS2 systems), lists its contents, add new files, delete existing files, extract the boot sector in C-like format, write a new boot sector on the disk image and change its volumen name.


## Building DSKM

### Dependencies

* Linux, Mac, other POSIX OSes: standard GCC or CLANG compiler. 
* Windows: any POSIX-compatible environment. Additionally, Pelles C is directly supported. This fantastic IDE and compiler is the recommended option for Windows systems: https://pellesc.se/


### Compiling

DSKM has been written to support any C flavour starting at venerable C89 dialect. Any compiler such as GCC or CLANG is enough to build DSKM.

* POSIX systems: 
```
gcc -std=c89 -o dskm dskm.c
```

or just:

```
chmod +x build.sh
./build.sh
```

* Windows systems:

Use MSYS, WSL or any other compatibility layer, or open the project (Dskm.ppj file) in PELLES C, one of the best C-oriented IDE and compilers for the Windows platform. DSKM will compile without modifications. Download PELLES C for free at https://pellesc.se/

## Automated tests

The integration tests build DSKM with GCC and run it against temporary disk
images. They verify the supported MSX-DOS boot-sector variants, FAT12 BPB and
FAT layout, mirrored FAT copies, file allocation and extraction, directory
operations, wildcard selection, volume labels, and boot-sector commands.

Run them from the repository root with Python 3:

```
python3 -m unittest discover -s tests -v
```

Set `CC` to select another C compiler, for example `CC=clang`. Test images and
the compiled executable are created in temporary directories.


### Executing program

Execute command *dskm* (POSIX) or *dskm.exe* (Windows) at the command line. When invoked without additional parameters, DSKM will show the help text:

```
Usage:

	dskm <command> <path to dsk image> [args...]

	Command list:

		a   add files to dsk file (create dsk image if it does not exist)
		l   list contents
		x   extract files from dsk image
		d   delete files from dsk image
		c   create an empty dsk image (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)
		m   write MSX-DOS boot sector (by default it writes DOS1 boot sector; use -2 switch for DOS2 boot sector)
		p   dump boot sector data in hexadecimal format
		n   change volume name

	Option list:

		-2  Uses MSX-DOS2 boot sector
		-d  Create double sided dsk file (720 KB size; by default it creates a 360 KB single sided dsk)
		-y  Assume YES to any question

		NOTE: file arguments containing wildcards must be quote escaped on some Unix-alike systems.
		NOTE: subdirs not supported yet!
```

## Known issues and limitations

* Long name files are not supported or converted to its short form (8+3 length).
* DOS2 is not fully supported (not subdirectories yet).


## Authors

DSKM was written in 2019 by Colpocorto from project MSXwiki.org

https://github.com/Colpocorto


## License

This project is licensed under the GPL3 License - see the LICENSE.md file for details