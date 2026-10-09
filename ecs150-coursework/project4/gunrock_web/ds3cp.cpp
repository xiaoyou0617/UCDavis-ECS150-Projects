#include <iostream>
#include <string>

#include <fcntl.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include "LocalFileSystem.h"
#include "Disk.h"
#include "ufs.h"

using namespace std;

int main(int argc, char *argv[]) {
  if (argc != 4) {
    cerr << argv[0] << ": diskImageFile src_file dst_inode" << endl;
    cerr << "For example:" << endl;
    cerr << "    $ " << argv[0] << " tests/disk_images/a.img dthread.cpp 3" << endl;
    return 1;
  }

  // Parse command line arguments
  /*
  Disk *disk = new Disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem *fileSystem = new LocalFileSystem(disk);
  string srcFile = string(argv[2]);
  int dstInode = stoi(argv[3]);
  */

  Disk disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem fileSystem(&disk);
  string srcFile = string(argv[2]);
  int dstInode = stoi(argv[3]);
  int status;

  // first, read the file from the source path
  int fd = open(srcFile.data(), O_RDONLY);
  if (fd < 0) {
    cerr << "Could not write to dst_file" << endl;
    return 1;
  }

  char buf[1024];
  string fileData;
  while (true) {
    status = read(fd, buf, 1024);
    if (status < 0) {
      close(fd);
      cerr << "Could not write to dst_file" << endl;
      return 1;
    } else if (status == 0) {
      break;
    }

    for (int i = 0; i < status; i++) {
      fileData.push_back(buf[i]);
    }
  }

  close(fd);

  // Write directly to the existing destination file.
  status = fileSystem.write(dstInode, fileData.data(), fileData.size());
  if (status < 0) {
    cerr << "Could not write to dst_file" << endl;
    return 1;
  }
  
  return 0;
}
