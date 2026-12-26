import os
import re
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SECTOR_SIZE = 512
CLUSTER_SIZE = 1024
FAT12_EOC = 0xFF8


def u16(data, offset):
    return int.from_bytes(data[offset : offset + 2], "little")


def fat12_get(fat, cluster):
    offset = cluster * 3 // 2
    if cluster & 1:
        return ((fat[offset] >> 4) | (fat[offset + 1] << 4)) & 0xFFF
    return (fat[offset] | ((fat[offset + 1] & 0x0F) << 8)) & 0xFFF


def fat12_set(fat, cluster, value):
    offset = cluster * 3 // 2
    if cluster & 1:
        fat[offset] = (fat[offset] & 0x0F) | ((value << 4) & 0xF0)
        fat[offset + 1] = (value >> 4) & 0xFF
    else:
        fat[offset] = value & 0xFF
        fat[offset + 1] = (fat[offset + 1] & 0xF0) | ((value >> 8) & 0x0F)


class Fat12Image:
    def __init__(self, path):
        self.path = Path(path)
        self.raw = bytearray(self.path.read_bytes())
        self.bytes_per_sector = u16(self.raw, 11)
        self.sectors_per_cluster = self.raw[13]
        self.reserved_sectors = u16(self.raw, 14)
        self.fat_count = self.raw[16]
        self.root_entries = u16(self.raw, 17)
        self.total_sectors = u16(self.raw, 19)
        self.media = self.raw[21]
        self.sectors_per_fat = u16(self.raw, 22)
        self.root_sectors = (
            self.root_entries * 32 + self.bytes_per_sector - 1
        ) // self.bytes_per_sector
        self.root_sector = (
            self.reserved_sectors + self.fat_count * self.sectors_per_fat
        )
        self.root_offset = self.root_sector * self.bytes_per_sector
        self.data_sector = self.root_sector + self.root_sectors
        self.data_offset = self.data_sector * self.bytes_per_sector
        self.data_clusters = (
            self.total_sectors - self.data_sector
        ) // self.sectors_per_cluster
        self.fat_size = self.sectors_per_fat * self.bytes_per_sector
        self.fat_offsets = [
            (self.reserved_sectors + i * self.sectors_per_fat)
            * self.bytes_per_sector
            for i in range(self.fat_count)
        ]
        self.fats = [
            self.raw[offset : offset + self.fat_size]
            for offset in self.fat_offsets
        ]

    def entry(self, cluster, copy=0):
        return fat12_get(self.fats[copy], cluster)

    def entries(self, include_deleted=False):
        result = []
        for index in range(self.root_entries):
            offset = self.root_offset + index * 32
            item = self.raw[offset : offset + 32]
            if item[0] == 0:
                break
            if item[0] == 0xE5 and not include_deleted:
                continue
            if item[0] == 0xE5:
                name = ""
                extension = ""
            else:
                name = bytes(item[0:8]).decode("ascii").rstrip()
                extension = bytes(item[8:11]).decode("ascii").rstrip()
            result.append(
                {
                    "name": name + (("." + extension) if extension else ""),
                    "raw_name": bytes(item[0:11]),
                    "attributes": item[11],
                    "start_cluster": u16(item, 26),
                    "size": int.from_bytes(item[28:32], "little"),
                    "offset": offset,
                    "raw": item,
                }
            )
        return result

    def chain(self, start_cluster):
        chain = []
        cluster = start_cluster
        while 2 <= cluster <= self.data_clusters + 1:
            if cluster in chain:
                raise AssertionError("FAT chain contains a cycle")
            chain.append(cluster)
            following = self.entry(cluster)
            if following >= FAT12_EOC:
                return chain
            if not 2 <= following <= self.data_clusters + 1:
                raise AssertionError("FAT chain points outside the data area")
            cluster = following
        raise AssertionError("Invalid starting cluster")

    def file_bytes(self, entry):
        if entry["size"] == 0:
            return b""
        chain = self.chain(entry["start_cluster"])
        needed = (entry["size"] + CLUSTER_SIZE - 1) // CLUSTER_SIZE
        if len(chain) != needed:
            raise AssertionError(
                "FAT chain length does not match the directory file size"
            )
        chunks = []
        for cluster in chain:
            offset = self.data_offset + (cluster - 2) * CLUSTER_SIZE
            chunks.append(self.raw[offset : offset + CLUSTER_SIZE])
        return b"".join(chunks)[: entry["size"]]

    def free_cluster_count(self):
        return sum(
            self.entry(cluster) == 0
            for cluster in range(2, self.data_clusters + 2)
        )

    def write(self):
        self.path.write_bytes(self.raw)


class DskmTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        compiler = shlex.split(os.environ.get("CC", "gcc"))
        if not compiler or shutil.which(compiler[0]) is None:
            raise unittest.SkipTest("A C compiler is required to run DSKM tests")
        cls.build_dir = tempfile.TemporaryDirectory(prefix="dskm-build-")
        cls.executable = Path(cls.build_dir.name) / "dskm"
        command = compiler + [
            "-std=c89",
            "-pedantic-errors",
            "-O2",
            "-o",
            str(cls.executable),
            str(ROOT / "dskm.c"),
        ]
        subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.build_dir.cleanup()

    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory(prefix="dskm-test-")
        self.work = Path(self.temp_dir.name)

    def tearDown(self):
        self.temp_dir.cleanup()

    def run_dskm(self, *args, input_text=None, cwd=None):
        return subprocess.run(
            [str(self.executable), *map(str, args)],
            cwd=cwd or self.work,
            input=input_text,
            text=True,
            capture_output=True,
            timeout=15,
        )

    def create_image(self, name="disk.dsk", double_sided=False, dos2=False):
        path = self.work / name
        args = ["c", path]
        if double_sided:
            args.append("-d")
        if dos2:
            args.append("-2")
        result = self.run_dskm(*args)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return path

    def add_source(self, name, content, directory=None):
        path = (directory or self.work) / name
        path.write_bytes(content)
        return path

    def assert_valid_msx_fat12(self, image, double_sided, dos2):
        self.assertEqual(len(image.raw), 737280 if double_sided else 368640)
        self.assertEqual(image.bytes_per_sector, 512)
        self.assertEqual(image.sectors_per_cluster, 2)
        self.assertEqual(image.reserved_sectors, 1)
        self.assertEqual(image.fat_count, 2)
        self.assertEqual(image.root_entries, 112)
        self.assertEqual(image.total_sectors, 1440 if double_sided else 720)
        self.assertEqual(image.media, 0xF9 if double_sided else 0xF8)
        self.assertEqual(image.sectors_per_fat, 3 if double_sided else 2)
        self.assertEqual(u16(image.raw, 24), 9)
        self.assertEqual(u16(image.raw, 26), 2 if double_sided else 1)
        self.assertEqual(image.data_clusters, 713 if double_sided else 354)
        self.assertLess(image.data_clusters, 4085)
        self.assertEqual(image.raw[0], 0xEB)
        self.assertEqual(len(image.fats), 2)
        self.assertEqual(image.fats[0], image.fats[1])
        self.assertEqual(image.entry(0), 0xF00 | image.media)
        self.assertEqual(image.entry(1), 0xFFF)
        if dos2:
            self.assertEqual(image.raw[30:32], b"\x18\x10")
            self.assertEqual(image.raw[32:38], b"VOL_ID")
            self.assertNotEqual(image.raw[39:43], b"\0\0\0\0")

    def test_create_all_msx_dos_disk_variants(self):
        for double_sided in (False, True):
            for dos2 in (False, True):
                with self.subTest(double_sided=double_sided, dos2=dos2):
                    image_path = self.create_image(
                        "variant.dsk", double_sided, dos2
                    )
                    image = Fat12Image(image_path)
                    self.assert_valid_msx_fat12(image, double_sided, dos2)
                    self.assertEqual(image.free_cluster_count(), image.data_clusters)

    def test_listing_reports_fat12_free_cluster_capacity(self):
        for double_sided, expected in ((False, 354), (True, 713)):
            with self.subTest(double_sided=double_sided):
                image_path = self.create_image(
                    "capacity.dsk", double_sided=double_sided
                )
                result = self.run_dskm("l", image_path)
                self.assertIn(f"Free space: {expected} KBytes", result.stdout)

    def test_add_and_extract_multi_cluster_file_matches_fat_chain(self):
        image_path = self.create_image()
        payload = bytes((index * 37) & 0xFF for index in range(2 * 1024 + 317))
        source = self.add_source("PAYLOAD.BIN", payload)
        result = self.run_dskm("a", image_path, source, "-y")
        self.assertIn("Adding PAYLOAD.BIN", result.stdout)

        image = Fat12Image(image_path)
        entry = next(item for item in image.entries() if item["name"] == "PAYLOAD.BIN")
        self.assertEqual(entry["size"], len(payload))
        self.assertEqual(image.file_bytes(entry), payload)
        self.assertEqual(len(image.chain(entry["start_cluster"])), 3)
        self.assertEqual(image.fats[0], image.fats[1])

        output = self.work / "extracted"
        output.mkdir()
        result = self.run_dskm("x", image_path, "PAYLOAD.BIN", "-y", cwd=output)
        self.assertIn("PAYLOAD.BIN", result.stdout)
        self.assertEqual((output / "PAYLOAD.BIN").read_bytes(), payload)

    def test_add_creates_missing_disk_image(self):
        image_path = self.work / "created-by-add.dsk"
        source = self.add_source("NEWFILE.TXT", b"created together")
        result = self.run_dskm("a", image_path, source, "-y")
        self.assertTrue(image_path.exists())
        image = Fat12Image(image_path)
        self.assertTrue(
            any(item["name"] == "NEWFILE.TXT" for item in image.entries()),
            "The add command did not add the file:\n" + result.stdout,
        )
        entry = next(item for item in image.entries() if item["name"] == "NEWFILE.TXT")
        self.assertEqual(image.file_bytes(entry), b"created together")

    def test_add_updates_existing_file_without_duplicate_directory_entry(self):
        image_path = self.create_image()
        source = self.add_source("UPDATE.DAT", b"first version")
        self.run_dskm("a", image_path, source, "-y")
        source.write_bytes(b"replacement" * 250)
        self.run_dskm("a", image_path, source, "-y")

        image = Fat12Image(image_path)
        entries = [item for item in image.entries() if item["name"] == "UPDATE.DAT"]
        self.assertEqual(len(entries), 1)
        self.assertEqual(entries[0]["size"], len(source.read_bytes()))
        self.assertEqual(image.file_bytes(entries[0]), source.read_bytes())
        self.assertEqual(image.fats[0], image.fats[1])

    def test_83_name_boundaries_and_long_name_rejection(self):
        image_path = self.create_image()
        valid = self.add_source("ABCDEFGH.XYZ", b"valid")
        too_long = self.add_source("TOO-LONG-NAME.TXT", b"rejected")
        result = self.run_dskm("a", image_path, valid, too_long, "-y")
        self.assertIn("Adding ABCDEFGH.XYZ", result.stdout)
        self.assertIn("Long name not supported", result.stdout)
        names = {entry["name"] for entry in Fat12Image(image_path).entries()}
        self.assertIn("ABCDEFGH.XYZ", names)
        self.assertNotIn("TOO-LONG-NAME.TXT", names)

    def test_dos_wildcards_for_names_and_extensions(self):
        image_path = self.create_image()
        sources = [
            self.add_source("ALPHA", b"extensionless"),
            self.add_source("ALPHA.TXT", b"text"),
            self.add_source("ALP.TXT", b"short"),
            self.add_source("BETA.TXT", b"other"),
        ]
        self.run_dskm("a", image_path, *sources, "-y")

        cases = [
            ("A*", {"ALPHA"}),
            ("A*.TXT", {"ALPHA.TXT", "ALP.TXT"}),
            ("A*.*", {"ALPHA", "ALPHA.TXT", "ALP.TXT"}),
            ("A??.TXT", {"ALP.TXT"}),
        ]
        for mask, expected in cases:
            with self.subTest(mask=mask):
                result = self.run_dskm("l", image_path, mask)
                listed = {
                    name
                    for name in ("ALPHA", "ALPHA.TXT", "ALP.TXT", "BETA.TXT")
                    if re.search(rf"(?m)^{re.escape(name)}\s", result.stdout)
                }
                self.assertEqual(listed, expected)

    def test_delete_releases_all_clusters_and_marks_directory_entry(self):
        image_path = self.create_image()
        payload = b"D" * (5 * CLUSTER_SIZE + 9)
        source = self.add_source("REMOVE.BIN", payload)
        self.run_dskm("a", image_path, source, "-y")
        image_before = Fat12Image(image_path)
        entry = next(item for item in image_before.entries() if item["name"] == "REMOVE.BIN")
        chain = image_before.chain(entry["start_cluster"])
        self.assertEqual(len(chain), 6)
        free_before = image_before.free_cluster_count()

        self.run_dskm("d", image_path, "REMOVE.BIN", "-y")
        image_after = Fat12Image(image_path)
        self.assertEqual(image_after.free_cluster_count(), free_before + len(chain))
        self.assertEqual(image_after.fats[0], image_after.fats[1])
        self.assertTrue(
            any(entry["raw"][0] == 0xE5 for entry in image_after.entries(True))
        )

    def test_empty_file_uses_zero_start_cluster_and_allocates_no_fat_clusters(self):
        image_path = self.create_image()
        source = self.add_source("EMPTY.TXT", b"")
        self.run_dskm("a", image_path, source, "-y")
        image = Fat12Image(image_path)
        entry = next(item for item in image.entries() if item["name"] == "EMPTY.TXT")
        self.assertEqual(entry["size"], 0)
        self.assertEqual(entry["start_cluster"], 0)
        self.assertEqual(image.free_cluster_count(), image.data_clusters)

    def test_overwriting_file_with_empty_file_releases_its_clusters(self):
        image_path = self.create_image()
        source = self.add_source("REPLACE.TXT", b"old contents" * 200)
        self.run_dskm("a", image_path, source, "-y")
        before = Fat12Image(image_path)
        old_entry = next(
            item for item in before.entries() if item["name"] == "REPLACE.TXT"
        )
        old_chain = before.chain(old_entry["start_cluster"])

        source.write_bytes(b"")
        self.run_dskm("a", image_path, source, "-y")
        after = Fat12Image(image_path)
        entry = next(item for item in after.entries() if item["name"] == "REPLACE.TXT")
        self.assertEqual(entry["size"], 0)
        self.assertEqual(entry["start_cluster"], 0)
        self.assertEqual(after.free_cluster_count(), before.free_cluster_count() + len(old_chain))

    def test_deleted_directory_entry_is_reused(self):
        image_path = self.create_image()
        for index in range(112):
            self.add_source(f"R{index:07d}.TXT", bytes([index % 256]))
        self.run_dskm("a", image_path, "*.TXT", "-y")
        self.run_dskm("d", image_path, "R0000000.TXT", "-y")
        second = self.add_source("SECOND.TXT", b"two")
        result = self.run_dskm("a", image_path, second, "-y")
        image = Fat12Image(image_path)
        entries = image.entries(include_deleted=True)
        self.assertEqual(
            sum(item["name"] == "SECOND.TXT" for item in entries),
            1,
            "Could not reuse a deleted root entry:\n" + result.stdout,
        )
        self.assertEqual(sum(item["raw"][0] == 0xE5 for item in entries), 0)

    def test_root_directory_capacity_is_enforced(self):
        image_path = self.create_image()
        for index in range(112):
            self.add_source(f"F{index:07d}.TXT", bytes([index % 256]))
        self.run_dskm("a", image_path, "*.TXT", "-y")
        self.add_source("EXTRA.TXT", b"x")
        result = self.run_dskm("a", image_path, "EXTRA.TXT", "-y")
        self.assertIn("Root directory is full", result.stdout)
        image = Fat12Image(image_path)
        self.assertEqual(len(image.entries()), 112)

    def test_disk_data_area_capacity_and_no_space_error(self):
        image_path = self.create_image(double_sided=True)
        payload = b"Z" * (713 * CLUSTER_SIZE)
        self.add_source("FULL.BIN", payload)
        result = self.run_dskm("a", image_path, "FULL.BIN", "-y")
        self.assertIn("Adding FULL.BIN", result.stdout)
        image = Fat12Image(image_path)
        self.assertEqual(image.free_cluster_count(), 0)
        entry = next(item for item in image.entries() if item["name"] == "FULL.BIN")
        self.assertEqual(len(image.chain(entry["start_cluster"])), 713)

        self.add_source("EXTRA.TXT", b"x")
        result = self.run_dskm("a", image_path, "EXTRA.TXT", "-y")
        self.assertIn("No enough free space", result.stdout)
        self.assertNotIn("EXTRA.TXT", {item["name"] for item in Fat12Image(image_path).entries()})

    def test_volume_label_command_writes_root_volume_entry(self):
        image_path = self.create_image(dos2=True)
        result = self.run_dskm("n", image_path, input_text="MSX_VOLUME1\n")
        self.assertIn("Volume name was changed", result.stdout)
        image = Fat12Image(image_path)
        labels = [item for item in image.entries() if item["attributes"] & 0x08]
        self.assertEqual(len(labels), 1)
        self.assertEqual(labels[0]["raw_name"], b"MSX_VOLUME1")
        self.assertIn("Volume name: MSX_VOLUME1", self.run_dskm("l", image_path).stdout)

    def test_boot_sector_dump_is_a_complete_hex_representation(self):
        image_path = self.create_image(dos2=True)
        result = self.run_dskm("p", image_path)
        values = re.findall(r"0x([0-9a-fA-F]{2})", result.stdout)
        self.assertEqual(len(values), SECTOR_SIZE)
        self.assertEqual(bytes(int(value, 16) for value in values), image_path.read_bytes()[:512])

    def test_boot_sector_rewrite_changes_only_the_boot_sector(self):
        image_path = self.create_image(double_sided=True)
        source = self.add_source("KEEP.DAT", b"preserve filesystem data")
        self.run_dskm("a", image_path, source, "-y")
        before = image_path.read_bytes()
        result = self.run_dskm("m", image_path, "-2")
        self.assertIn("Ok.", result.stdout)
        after = image_path.read_bytes()

        self.assertEqual(after[512:], before[512:])
        image = Fat12Image(image_path)
        self.assert_valid_msx_fat12(image, double_sided=True, dos2=True)
        self.assertEqual(image.fats[0], image.fats[1])

    def test_fat12_even_and_odd_entries_are_mirrored(self):
        image_path = self.create_image()
        for name, payload in (
            ("ONE.BIN", b"1"),
            ("TWO.BIN", b"2"),
            ("THREE.BIN", b"3"),
        ):
            self.add_source(name, payload)
        self.run_dskm("a", image_path, "*.BIN", "-y")
        image = Fat12Image(image_path)

        starts = {
            entry["name"]: entry["start_cluster"] for entry in image.entries()
        }
        self.assertEqual(set(starts.values()), {2, 3, 4})
        self.assertTrue(all(image.entry(cluster) == 0xFFF for cluster in starts.values()))
        self.assertEqual(image.fats[0], image.fats[1])

    def test_cyclic_fat_chain_delete_terminates_without_freeing_reserved_entries(self):
        image_path = self.create_image()
        source = self.add_source("CYCLE.BIN", b"C" * (2 * CLUSTER_SIZE))
        self.run_dskm("a", image_path, source, "-y")

        image = Fat12Image(image_path)
        entry = next(item for item in image.entries() if item["name"] == "CYCLE.BIN")
        chain = image.chain(entry["start_cluster"])
        self.assertEqual(len(chain), 2)
        for copy in image.fats:
            fat12_set(copy, chain[-1], chain[0])
        image.raw[image.fat_offsets[0] : image.fat_offsets[0] + image.fat_size] = image.fats[0]
        image.raw[image.fat_offsets[1] : image.fat_offsets[1] + image.fat_size] = image.fats[1]
        image.write()

        result = self.run_dskm("d", image_path, "CYCLE.BIN", "-y")
        self.assertEqual(result.returncode, 0)
        after = Fat12Image(image_path)
        self.assertEqual(after.entry(0), 0xF00 | after.media)
        self.assertEqual(after.entry(1), 0xFFF)
        self.assertTrue(all(after.entry(cluster) == 0 for cluster in chain))

    def test_implicit_yes_and_declined_confirmation(self):
        image_path = self.create_image()
        source = self.add_source("PROMPT.TXT", b"prompt behavior")
        declined = self.run_dskm("a", image_path, source, input_text="n\n")
        self.assertNotIn("Adding PROMPT.TXT", declined.stdout)
        self.assertEqual(Fat12Image(image_path).entries(), [])

        accepted = self.run_dskm("a", image_path, source, "-y")
        self.assertIn("Adding PROMPT.TXT", accepted.stdout)

    def test_missing_image_is_reported_without_creating_it(self):
        image_path = self.work / "missing.dsk"
        result = self.run_dskm("l", image_path)
        self.assertIn("DSK file does not exist", result.stdout)
        self.assertFalse(image_path.exists())

    def test_list_and_extract_filters_select_matching_entries(self):
        image_path = self.create_image()
        contents = {
            "ALPHA.TXT": b"alpha",
            "BETA.TXT": b"beta",
            "ALPHA.BIN": b"binary",
        }
        for name, payload in contents.items():
            self.add_source(name, payload)
        self.run_dskm("a", image_path, "*.TXT", "*.BIN", "-y")

        listed = self.run_dskm("l", image_path, "*.TXT")
        self.assertIn("ALPHA.TXT", listed.stdout)
        self.assertIn("BETA.TXT", listed.stdout)
        self.assertNotIn("ALPHA.BIN", listed.stdout)

        output = self.work / "filtered"
        output.mkdir()
        self.run_dskm("x", image_path, "B*.TXT", "-y", cwd=output)
        self.assertEqual((output / "BETA.TXT").read_bytes(), b"beta")
        self.assertFalse((output / "ALPHA.TXT").exists())


if __name__ == "__main__":
    unittest.main()
