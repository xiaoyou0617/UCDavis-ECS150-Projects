#include <iostream>
#include <string>
#include <vector>

#include "LocalFileSystem.h"
#include "Disk.h"
#include "ufs.h"

using namespace std;

int main(int argc, char *argv[]) {
  if (argc != 4) {
    cerr << "Error creating file" << endl;
    return 1;
  }

  // Parse command line arguments
  /*
  Disk *disk = new Disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem *fileSystem = new LocalFileSystem(disk);
  int parentInode = stoi(argv[2]);
  string fileName = string(argv[3]);
  */

  Disk disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem fileSystem(&disk);
  int parentInode = stoi(argv[2]);
  string fileName = string(argv[3]);
  int status;

  status = fileSystem.create(parentInode, UFS_REGULAR_FILE, fileName);
  if (status < 0) {
    cerr << "Error creating file" << endl;
    return 1;
  }
  
  return 0;
}
