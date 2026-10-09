#include <iostream>
#include <string>
#include <vector>

#include "LocalFileSystem.h"
#include "Disk.h"
#include "ufs.h"

using namespace std;


int main(int argc, char *argv[]) {
  if (argc != 3) {
    cerr << "Error reading file" << endl;
    return 1;
  }

  Disk disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem fileSystem(&disk);
  int inodeNumber = stoi(argv[2]);

  inode_t inode;
  int status = fileSystem.stat(inodeNumber, &inode);

  if (status < 0) {
    cerr << "Error reading file" << endl;
    return 1;
  }

  if (inode.type != UFS_REGULAR_FILE) {
    cerr << "Error reading file" << endl;
    return 1;
  }

  // Read before producing normal output; vector cleans up on every return path.
  vector<unsigned char> buffer(inode.size);
  status = fileSystem.read(inodeNumber, buffer.data(), inode.size);
  if (status != inode.size) {
    cerr << "Error reading file" << endl;
    return 1;
  }

  cout << "File blocks" << endl;
  int block_num = (inode.size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  for (int i = 0; i < block_num; i++) {
    cout << inode.direct[i] << endl;
  }
  cout << endl;

  cout << "File data" << endl;
  // Preserve all file bytes, including embedded NULs, without adding a newline.
  if (status > 0) {
    cout.write(reinterpret_cast<const char*>(buffer.data()), status);
  }

  return 0;
}
