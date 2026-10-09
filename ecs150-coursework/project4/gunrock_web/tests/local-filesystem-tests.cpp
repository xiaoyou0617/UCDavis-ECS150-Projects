// Standalone regression tests for LocalFileSystem (not the CLI/HTTP layer).
// Build this file with LocalFileSystem.cpp and Disk.cpp, then run with:
//   localfs-tests <fresh scratch directory containing mkfs> <disk_images dir>
// All modification tests operate on generated images in the scratch directory.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <sys/wait.h>
#include <unistd.h>

#include "LocalFileSystem.h"

using namespace std;

static string scratch;
static int checks = 0;

void check(bool condition, const string& message) {
  checks++;
  if (!condition) {
    cerr << "FAIL: " << message << endl;
    exit(1);
  }
}

string image(const string& label, int inodes, int blocks) {
  string path = scratch + "/" + label + ".img";
  string executable = scratch + "/mkfs";
  string inodeCount = to_string(inodes), blockCount = to_string(blocks);
  pid_t pid = fork();
  check(pid >= 0, "fork mkfs");
  if (pid == 0) {
    int output = open("/dev/null", O_WRONLY);
    if (output >= 0) {
      dup2(output, STDOUT_FILENO);
      close(output);
    }
    execl(executable.c_str(), executable.c_str(), "-f", path.c_str(),
          "-i", inodeCount.c_str(), "-d", blockCount.c_str(),
          static_cast<char*>(nullptr));
    _exit(127);
  }
  int status = 0;
  check(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
        WEXITSTATUS(status) == 0, "format " + label);
  return path;
}

vector<char> snapshot(const string& path) {
  ifstream input(path, ios::binary);
  check(input.good(), "open snapshot");
  return vector<char>(istreambuf_iterator<char>(input), istreambuf_iterator<char>());
}

vector<unsigned char> payload(int size, int seed) {
  vector<unsigned char> bytes(size);
  for (int i = 0; i < size; i++) {
    bytes[i] = static_cast<unsigned char>((i * 37 + seed) % 256);
  }
  return bytes;
}

bool bit(const vector<unsigned char>& bitmap, int index) {
  return (bitmap[index / 8] & (1u << (index % 8))) != 0;
}

void mark(vector<unsigned char>& bitmap, int index) {
  bitmap[index / 8] |= static_cast<unsigned char>(1u << (index % 8));
}

inode_t statInode(LocalFileSystem& fs, int number) {
  inode_t inode = {};
  check(fs.stat(number, &inode) == 0, "stat allocated inode");
  return inode;
}

vector<dir_ent_t> directory(LocalFileSystem& fs, int number) {
  inode_t inode = statInode(fs, number);
  check(inode.type == UFS_DIRECTORY, "directory type");
  vector<dir_ent_t> entries(inode.size / sizeof(dir_ent_t));
  check(fs.read(number, entries.data(), inode.size) == inode.size,
        "read directory bytes");
  return entries;
}

void expectData(LocalFileSystem& fs, int number,
                const vector<unsigned char>& expected) {
  inode_t inode = statInode(fs, number);
  check(inode.size == static_cast<int>(expected.size()), "persisted file size");
  vector<unsigned char> output(expected.size() + 16, 0xa5);
  check(fs.read(number, output.data(), static_cast<int>(output.size())) == inode.size,
        "read clamps to file size");
  check(equal(expected.begin(), expected.end(), output.begin()), "file content");
  check(all_of(output.begin() + expected.size(), output.end(),
               [](unsigned char byte) { return byte == 0xa5; }),
        "read does not overwrite beyond returned bytes");
}

// Check that every allocated block has exactly one owning inode, every live
// inode is reachable, all directory links are valid, and padding stays unused.
void consistent(LocalFileSystem& fs) {
  super_t super;
  fs.readSuperBlock(&super);
  vector<unsigned char> inodeBits(super.inode_bitmap_len * UFS_BLOCK_SIZE);
  vector<unsigned char> dataBits(super.data_bitmap_len * UFS_BLOCK_SIZE);
  vector<inode_t> inodes(super.inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t));
  fs.readInodeBitmap(&super, inodeBits.data());
  fs.readDataBitmap(&super, dataBits.data());
  fs.readInodeRegion(&super, inodes.data());
  vector<int> owners(super.num_data, 0), links(super.num_inodes, 0);
  check(bit(inodeBits, 0), "root remains allocated");
  for (int i = 0; i < super.num_inodes; i++) {
    if (!bit(inodeBits, i)) {
      continue;
    }
    const inode_t& inode = inodes[i];
    check(inode.type == UFS_DIRECTORY || inode.type == UFS_REGULAR_FILE,
          "valid inode type");
    check(inode.size >= 0 && inode.size <= MAX_FILE_SIZE, "valid inode size");
    int blocks = (inode.size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
    for (int j = 0; j < blocks; j++) {
      int relative = static_cast<int>(inode.direct[j]) - super.data_region_addr;
      check(relative >= 0 && relative < super.num_data, "data pointer range");
      check(bit(dataBits, relative), "referenced data block allocated");
      check(++owners[relative] == 1, "no shared data blocks");
    }
    if (inode.type == UFS_DIRECTORY) {
      vector<dir_ent_t> entries = directory(fs, i);
      check(entries.size() >= 2, "dot entries retained");
      check(fs.lookup(i, ".") == i, "dot points to self");
      int parent = fs.lookup(i, "..");
      check(parent >= 0 && parent < super.num_inodes && bit(inodeBits, parent) &&
            inodes[parent].type == UFS_DIRECTORY, "dot-dot points to parent");
      set<string> names;
      for (const dir_ent_t& entry : entries) {
        check(entry.inum >= 0 && entry.inum < super.num_inodes &&
              bit(inodeBits, entry.inum), "directory entry allocated");
        string name(entry.name);
        check(names.insert(name).second, "unique directory names");
        if (name != "." && name != "..") {
          links[entry.inum]++;
        }
      }
    }
  }
  for (int i = 0; i < super.num_data; i++) {
    check(bit(dataBits, i) == (owners[i] == 1), "no leaked allocated data blocks");
  }
  for (int i = 1; i < super.num_inodes; i++) {
    check(bit(inodeBits, i) == (links[i] == 1), "no orphaned inodes");
  }
  bool paddingClear = true;
  for (int i = super.num_data; i < static_cast<int>(dataBits.size()) * 8; i++) {
    paddingClear = paddingClear && !bit(dataBits, i);
  }
  for (int i = super.num_inodes; i < static_cast<int>(inodeBits.size()) * 8; i++) {
    paddingClear = paddingClear && !bit(inodeBits, i);
  }
  check(paddingClear, "bitmap padding is not allocated");
}

void functional() {
  string path = image("functional", 256, 128);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  check(fs.lookup(0, ".") == 0 && fs.lookup(0, "..") == 0, "root lookup");
  int file = fs.create(0, UFS_REGULAR_FILE, "f");
  check(file == 1, "lowest free inode");
  vector<char> before = snapshot(path);
  check(fs.create(0, UFS_REGULAR_FILE, "f") == file, "idempotent create");
  check(fs.create(0, UFS_DIRECTORY, "f") == -EINVALIDTYPE, "type conflict");
  check(fs.create(-1, UFS_REGULAR_FILE, "bad") == -EINVALIDINODE, "invalid parent");
  check(fs.create(file, UFS_REGULAR_FILE, "bad") == -EINVALIDINODE, "file parent");
  check(fs.create(0, 99, "bad") == -EINVALIDTYPE, "invalid create type");
  check(fs.create(0, UFS_REGULAR_FILE, "") == -EINVALIDNAME, "empty name");
  check(fs.create(0, UFS_REGULAR_FILE, string(28, 'n')) == -EINVALIDNAME, "long name");
  check(fs.create(0, UFS_REGULAR_FILE, "a/b") == -EINVALIDNAME, "slash in name");
  check(fs.create(0, UFS_REGULAR_FILE, string("a\0b", 3)) == -EINVALIDNAME,
        "embedded NUL in name");
  check(fs.create(0, UFS_DIRECTORY, ".") == 0, "existing dot directory");
  check(snapshot(path) == before, "failed/idempotent creates leave disk unchanged");
  int longName = fs.create(0, UFS_REGULAR_FILE, string(27, 'n'));
  check(longName == 2, "27-byte name accepted");
  check(fs.unlink(0, string(27, 'n')) == 0, "unlink longest valid name");
  int neighbor = fs.create(0, UFS_REGULAR_FILE, "neighbor");
  vector<unsigned char> neighborData = payload(4097, 13);
  check(fs.write(neighbor, neighborData.data(), neighborData.size()) == 4097,
        "write neighbor");

  const int sizes[] = {0, 1, 4095, 4096, 4097, 8192, MAX_FILE_SIZE, 17, 0};
  for (int size : sizes) {
    inode_t previous = statInode(fs, file);
    vector<unsigned char> bytes = payload(size, size % 23);
    check(fs.write(file, bytes.data(), size) == size, "boundary write");
    inode_t current = statInode(fs, file);
    int oldBlocks = (previous.size + 4095) / 4096;
    int newBlocks = (size + 4095) / 4096;
    for (int i = 0; i < min(oldBlocks, newBlocks); i++) {
      check(previous.direct[i] == current.direct[i], "reuse existing block prefix");
    }
    expectData(fs, file, bytes);
    vector<unsigned char> prefix(size / 2 + 8, 0xa5);
    int count = size / 2;
    check(fs.read(file, prefix.data(), count) == count, "prefix read count");
    check(equal(bytes.begin(), bytes.begin() + count, prefix.begin()), "prefix data");
    expectData(fs, neighbor, neighborData);
    consistent(fs);
    Disk reopenedDisk(path, UFS_BLOCK_SIZE);
    LocalFileSystem reopened(&reopenedDisk);
    expectData(reopened, file, bytes);
  }
  before = snapshot(path);
  inode_t ignored;
  check(fs.stat(-1, &ignored) == -EINVALIDINODE, "negative stat");
  check(fs.stat(256, &ignored) == -EINVALIDINODE, "out-of-range stat");
  check(fs.lookup(256, "f") == -EINVALIDINODE, "out-of-range lookup");
  check(fs.write(file, nullptr, -1) == -EINVALIDSIZE, "negative write size");
  check(fs.write(file, nullptr, MAX_FILE_SIZE + 1) == -EINVALIDSIZE, "oversize write");
  check(fs.write(0, nullptr, 0) == -EINVALIDTYPE, "public directory write rejected");
  check(fs.read(file, nullptr, -1) == -EINVALIDSIZE, "negative read size");
  check(fs.unlink(0, "missing") == 0, "missing unlink succeeds");
  check(fs.unlink(0, ".") == -EUNLINKNOTALLOWED, "protect dot");
  check(fs.unlink(0, "..") == -EUNLINKNOTALLOWED, "protect dot-dot");
  check(fs.unlink(file, "x") == -EINVALIDINODE, "invalid unlink parent");
  check(snapshot(path) == before, "validation errors leave disk unchanged");
  int dir = fs.create(0, UFS_DIRECTORY, "dir");
  check(dir > 0 && fs.lookup(dir, ".") == dir && fs.lookup(dir, "..") == 0,
        "new directory dot entries");
  int child = fs.create(dir, UFS_REGULAR_FILE, "child");
  vector<unsigned char> bytes = payload(4097, 29);
  check(fs.write(child, bytes.data(), bytes.size()) == 4097, "nested file write");
  before = snapshot(path);
  check(fs.unlink(0, "dir") == -EDIRNOTEMPTY, "reject nonempty directory");
  check(snapshot(path) == before, "nonempty unlink leaves disk unchanged");
  check(fs.unlink(dir, "child") == 0 && fs.stat(child, &ignored) == -EINVALIDINODE,
        "free child inode");
  check(fs.unlink(0, "dir") == 0 && fs.lookup(0, "dir") == -ENOTFOUND,
        "remove empty directory");
  consistent(fs);
  before = snapshot(path);
  disk.beginTransaction();
  int tx = fs.create(0, UFS_DIRECTORY, "tx");
  int txFile = fs.create(tx, UFS_REGULAR_FILE, "child");
  check(fs.write(txFile, bytes.data(), bytes.size()) == 4097, "transaction write");
  check(fs.unlink(0, "neighbor") == 0, "transaction unlink");
  disk.rollback();
  check(snapshot(path) == before, "outer transaction restores exact image");
  expectData(fs, neighbor, neighborData);
  disk.beginTransaction();
  check(fs.create(0, UFS_REGULAR_FILE, "committed") > 0, "transaction create");
  disk.commit();
  check(fs.lookup(0, "committed") > 0, "outer transaction commit");
  consistent(fs);
  cout << "PASS functional, read/write boundaries, persistence, and transactions\n";
}

void fullDisk() {
  string path = image("full-data", 64, 32);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  int a = fs.create(0, UFS_REGULAR_FILE, "a");
  int b = fs.create(0, UFS_REGULAR_FILE, "b");
  int c = fs.create(0, UFS_REGULAR_FILE, "c");
  vector<unsigned char> large = payload(MAX_FILE_SIZE, 4);
  check(fs.write(a, large.data(), large.size()) == MAX_FILE_SIZE, "fill 30 blocks");
  vector<unsigned char> more = payload(8192, 7);
  check(fs.write(b, more.data(), more.size()) == 4096, "short write uses final block");
  expectData(fs, b, vector<unsigned char>(more.begin(), more.begin() + 4096));
  unsigned int originalBlock = statInode(fs, b).direct[0];
  check(fs.write(c, more.data(), 1) == 0, "zero-byte short write on full disk");
  vector<char> before = snapshot(path);
  check(fs.create(0, UFS_DIRECTORY, "dir") == -ENOTENOUGHSPACE,
        "directory allocation fails on full disk");
  check(snapshot(path) == before, "failed directory creation is atomic");
  check(fs.create(0, UFS_REGULAR_FILE, "empty") > 0,
        "empty file needs no data block if parent has room");
  vector<unsigned char> replacement = payload(6000, 55);
  check(fs.write(b, replacement.data(), replacement.size()) == 4096,
        "reuse old block while full");
  check(statInode(fs, b).direct[0] == originalBlock, "full-disk block reuse");
  expectData(fs, b, vector<unsigned char>(replacement.begin(), replacement.begin() + 4096));
  consistent(fs);
  unsigned int lowestFreed = statInode(fs, a).direct[0];
  check(fs.write(a, nullptr, 0) == 0, "truncate releases blocks");
  check(fs.write(b, more.data(), 4097) == 4097, "grow after freeing space");
  inode_t grown = statInode(fs, b);
  check(grown.direct[0] == originalBlock && grown.direct[1] == lowestFreed,
        "retain old prefix and allocate lowest free block");
  expectData(fs, b, vector<unsigned char>(more.begin(), more.begin() + 4097));
  check(fs.unlink(0, "b") == 0, "unlink releases data");
  check(fs.create(0, UFS_REGULAR_FILE, "replacement") == b, "lowest free inode reused");
  consistent(fs);
  cout << "PASS data-full short writes, truncation, and resource reuse\n";
}

void inodeAndPaddingLimits() {
  string path = image("inode-full", 32, 32);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  for (int i = 1; i < 32; i++) {
    check(fs.create(0, UFS_REGULAR_FILE, "f" + to_string(i)) == i,
          "allocate consecutive inodes");
  }
  vector<char> before = snapshot(path);
  check(fs.create(0, UFS_REGULAR_FILE, "overflow") == -ENOTENOUGHSPACE,
        "ignore inode bitmap padding");
  check(snapshot(path) == before, "inode-full failure unchanged");
  check(fs.create(0, UFS_REGULAR_FILE, "f1") == 1, "idempotent create when full");
  check(fs.unlink(0, "f9") == 0, "free inode across bitmap byte boundary");
  check(fs.create(0, UFS_DIRECTORY, "reused") == 9, "reuse freed inode bit");
  consistent(fs);

  string oddPath = image("odd-limits", 35, 33);
  Disk oddDisk(oddPath, UFS_BLOCK_SIZE);
  LocalFileSystem odd(&oddDisk);
  int a = odd.create(0, UFS_REGULAR_FILE, "a");
  int b = odd.create(0, UFS_REGULAR_FILE, "b");
  vector<unsigned char> bytes = payload(MAX_FILE_SIZE, 16);
  check(odd.write(a, bytes.data(), bytes.size()) == MAX_FILE_SIZE, "odd disk first write");
  check(odd.write(b, bytes.data(), 3 * UFS_BLOCK_SIZE) == 2 * UFS_BLOCK_SIZE,
        "non-byte-aligned data count stops at real limit");
  super_t super;
  odd.readSuperBlock(&super);
  check(statInode(odd, b).direct[1] == static_cast<unsigned int>(super.data_region_addr + 32),
        "last real block allocated");
  consistent(odd);
  cout << "PASS inode exhaustion and bitmap padding limits\n";
}

void parentGrowth() {
  string path = image("parent-growth", 256, 32);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  for (int i = 0; i < 126; i++) {
    check(fs.create(0, UFS_REGULAR_FILE, "f" + to_string(i)) == i + 1,
          "fill parent block");
  }
  inode_t parent = statInode(fs, 0);
  check(parent.size == UFS_BLOCK_SIZE, "parent exactly one block");
  int filler = fs.lookup(0, "f0");
  vector<unsigned char> bytes = payload(MAX_FILE_SIZE, 35);
  check(fs.write(filler, bytes.data(), bytes.size()) == MAX_FILE_SIZE, "leave one block free");
  vector<char> before = snapshot(path);
  check(fs.create(0, UFS_DIRECTORY, "child") == -ENOTENOUGHSPACE,
        "child and parent growth together need two blocks");
  check(snapshot(path) == before, "parent-growth failure does not leak child allocation");
  check(fs.write(filler, bytes.data(), 29 * UFS_BLOCK_SIZE) == 29 * UFS_BLOCK_SIZE,
        "make two blocks free");
  int child = fs.create(0, UFS_DIRECTORY, "child");
  check(child == 127 && fs.lookup(0, "child") == child, "entry in second parent block");
  inode_t grown = statInode(fs, 0);
  check(grown.size == UFS_BLOCK_SIZE + static_cast<int>(sizeof(dir_ent_t)) &&
        grown.direct[0] == parent.direct[0], "parent grows without moving first block");
  consistent(fs);
  check(fs.unlink(0, "child") == 0, "remove entry in second block");
  inode_t shrunk = statInode(fs, 0);
  check(shrunk.size == UFS_BLOCK_SIZE && shrunk.direct[0] == parent.direct[0],
        "free trailing parent block");
  for (int i = 0; i < 126; i++) {
    check(fs.lookup(0, "f" + to_string(i)) == i + 1, "other parent entries preserved");
  }
  check(fs.create(0, UFS_REGULAR_FILE, "last") == child, "grow with regular file");
  check(fs.unlink(0, "f0") == 0, "remove first ordinary entry and compact");
  check(fs.lookup(0, "last") == child && fs.lookup(0, "f125") == 126,
        "compaction preserves following entries");
  consistent(fs);
  cout << "PASS directory boundary growth/shrink and allocation failure atomicity\n";
}

void maximumDirectory() {
  string path = image("max-directory", 4096, 32);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  super_t super;
  fs.readSuperBlock(&super);
  vector<inode_t> inodes(super.inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t));
  vector<unsigned char> inodeBits(super.inode_bitmap_len * UFS_BLOCK_SIZE, 0);
  vector<unsigned char> dataBits(super.data_bitmap_len * UFS_BLOCK_SIZE, 0);
  vector<dir_ent_t> entries(MAX_FILE_SIZE / sizeof(dir_ent_t));
  inodes[0].type = UFS_DIRECTORY;
  inodes[0].size = MAX_FILE_SIZE;
  mark(inodeBits, 0);
  strcpy(entries[0].name, ".");
  strcpy(entries[1].name, "..");
  for (size_t i = 2; i < entries.size(); i++) {
    int number = static_cast<int>(i - 1);
    string name = "f" + to_string(number);
    strcpy(entries[i].name, name.c_str());
    entries[i].inum = number;
    inodes[number].type = UFS_REGULAR_FILE;
    mark(inodeBits, number);
  }
  for (int i = 0; i < DIRECT_PTRS; i++) {
    inodes[0].direct[i] = super.data_region_addr + i;
    mark(dataBits, i);
    disk.writeBlock(inodes[0].direct[i],
                    reinterpret_cast<unsigned char*>(entries.data()) + i * UFS_BLOCK_SIZE);
  }
  fs.writeInodeRegion(&super, inodes.data());
  fs.writeInodeBitmap(&super, inodeBits.data());
  fs.writeDataBitmap(&super, dataBits.data());
  vector<char> before = snapshot(path);
  check(fs.create(0, UFS_REGULAR_FILE, "extra") == -ENOTENOUGHSPACE,
        "maximum directory cannot grow");
  check(fs.create(0, UFS_DIRECTORY, "extra") == -ENOTENOUGHSPACE,
        "maximum directory failure releases planned child block");
  check(snapshot(path) == before, "maximum-directory failures unchanged");
  check(fs.unlink(0, "f1") == 0, "shrink maximum directory");
  check(fs.create(0, UFS_REGULAR_FILE, "extra") == 1, "reuse slot at directory limit");
  consistent(fs);
  cout << "PASS maximum directory size\n";
}

void randomized() {
  string path = image("randomized", 64, 64);
  Disk disk(path, UFS_BLOCK_SIZE);
  LocalFileSystem fs(&disk);
  map<string, pair<int, vector<unsigned char>>> model;
  mt19937 random(162150);
  for (int step = 0; step < 250; step++) {
    string name = "f" + to_string(random() % 16);
    auto found = model.find(name);
    switch (random() % 3) {
      case 0: {
        int number = fs.create(0, UFS_REGULAR_FILE, name);
        check(number > 0, "random create");
        if (found == model.end()) {
          model[name] = make_pair(number, vector<unsigned char>());
        } else {
          check(number == found->second.first, "random idempotence");
        }
        break;
      }
      case 1: {
        if (found != model.end()) {
          int size = static_cast<int>(random() % (8 * UFS_BLOCK_SIZE + 1));
          vector<unsigned char> bytes = payload(size, step);
          int written = fs.write(found->second.first, bytes.data(), size);
          check(written >= 0 && written <= size, "random write count");
          bytes.resize(written);
          found->second.second = bytes;
        }
        break;
      }
      case 2:
        check(fs.unlink(0, name) == 0, "random unlink");
        model.erase(name);
        break;
    }
    for (const auto& item : model) {
      check(fs.lookup(0, item.first) == item.second.first, "random lookup");
      expectData(fs, item.second.first, item.second.second);
    }
    consistent(fs);
  }
  cout << "PASS 250 deterministic randomized operations\n";
}

// Read the provided fixtures only: compare filesystem reads against direct disk
// bytes, and verify directory lookup. Never call a modifying method here.
void readOnlyFixtures(const string& fixtureDirectory) {
  const char* names[] = {"a.img", "b.img", "c.img", "big_directory.img"};
  for (const char* name : names) {
    Disk disk(fixtureDirectory + "/" + name, UFS_BLOCK_SIZE);
    LocalFileSystem fs(&disk);
    super_t super;
    fs.readSuperBlock(&super);
    vector<unsigned char> bits(super.inode_bitmap_len * UFS_BLOCK_SIZE);
    fs.readInodeBitmap(&super, bits.data());
    for (int i = 0; i < super.num_inodes; i++) {
      inode_t inode;
      if (!bit(bits, i)) {
        check(fs.stat(i, &inode) == -EINVALIDINODE, "fixture unallocated inode");
        continue;
      }
      inode = statInode(fs, i);
      vector<unsigned char> expected(inode.size);
      for (int block = 0; block < (inode.size + 4095) / 4096; block++) {
        unsigned char bytes[UFS_BLOCK_SIZE];
        disk.readBlock(inode.direct[block], bytes);
        int count = min(UFS_BLOCK_SIZE, inode.size - block * UFS_BLOCK_SIZE);
        memcpy(expected.data() + block * UFS_BLOCK_SIZE, bytes, count);
      }
      expectData(fs, i, expected);
      if (inode.type == UFS_DIRECTORY) {
        for (const dir_ent_t& entry : directory(fs, i)) {
          if (entry.inum >= 0) {
            check(fs.lookup(i, entry.name) == entry.inum, "fixture directory lookup");
          }
        }
      }
    }
  }
  cout << "PASS four original read-only fixtures\n";
}

int main(int argc, char* argv[]) {
  if (argc != 3) {
    cerr << "Usage: localfs-tests <scratch directory containing mkfs> <fixture directory>\n";
    return 1;
  }
  scratch = argv[1];
  functional();
  fullDisk();
  inodeAndPaddingLimits();
  parentGrowth();
  maximumDirectory();
  randomized();
  readOnlyFixtures(argv[2]);
  cout << "All 7 test groups passed (" << checks << " checks).\n";
  return 0;
}
