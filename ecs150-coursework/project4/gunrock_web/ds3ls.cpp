#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>

#include "StringUtils.h"
#include "LocalFileSystem.h"
#include "Disk.h"
#include "ufs.h"

using namespace std;

bool compareByName(const dir_ent_t& a, const dir_ent_t& b) {
  return std::strcmp(a.name, b.name) < 0;
}

int main(int argc, char *argv[]) {
  if (argc != 3) {
    cerr << argv[0] << ": diskImageFile directory" << endl;
    cerr << "For example:" << endl;
    cerr << "    $ " << argv[0] << " tests/disk_images/a.img /a/b" << endl;
    return 1;
  }

  // Automatic lifetime also cleans up correctly on every error return.
  Disk disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem fileSystem(&disk);
  string directory = string(argv[2]);

  int currentInodeNumber = UFS_ROOT_DIRECTORY_INODE_NUMBER;
  // The provided splitter omits empty components, including those in "/".
  vector<string> subdir = StringUtils::split(directory, '/');

  for (size_t i = 0; i < subdir.size(); i++) {
    int status = fileSystem.lookup(currentInodeNumber, subdir[i]);
    if (status < 0) {
      cerr << "Directory not found" << endl;
      return 1;
    }

    currentInodeNumber = status;
  }

  inode_t inode;
  int status = fileSystem.stat(currentInodeNumber, &inode);
  if (status < 0) {
    cerr << "Directory not found" << endl;
    return 1;
  }

  if (inode.type == UFS_REGULAR_FILE) {
    // Listing a file prints its identity, not its contents.
    cout << currentInodeNumber << '\t' << subdir.back() << '\n';
    return 0;
  }
  if (inode.type != UFS_DIRECTORY) {
    cerr << "Directory not found" << endl;
    return 1;
  }

  vector<dir_ent_t> entries(inode.size / sizeof(dir_ent_t));
  status = fileSystem.read(currentInodeNumber, entries.data(), inode.size);
  if (status != inode.size) {
    cerr << "Directory not found" << endl;
    return 1;
  }
  // Ignore unused slots before comparing names, but retain "." and "..".
  vector<dir_ent_t> new_entries;
  for (const auto& entry : entries) {
      if (entry.inum >= 0) {
          new_entries.push_back(entry);
      }
  }

  entries.swap(new_entries);
  sort(entries.begin(), entries.end(), compareByName);
  for (const dir_ent_t& entry : entries) {
    cout << entry.inum << '\t' << entry.name << '\n';
  }

  return 0;
}
