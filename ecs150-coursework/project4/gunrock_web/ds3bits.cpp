#include <iostream>
#include <string>
#include <algorithm>
#include <cstring>

#include "LocalFileSystem.h"
#include "Disk.h"
#include "ufs.h"

using namespace std;


int main(int argc, char *argv[]) {
  if (argc != 2) {
    cerr << argv[0] << ": diskImageFile" << endl;
    return 1;
  }

  // Parse command line arguments
  /*
  Disk *disk = new Disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem *fileSystem = new LocalFileSystem(disk);
  */

  Disk disk(argv[1], UFS_BLOCK_SIZE);
  LocalFileSystem fileSystem(&disk);

  super_t super;
  fileSystem.readSuperBlock(&super);

  cout << "Super" << endl;
  cout << "inode_region_addr " << super.inode_region_addr << endl;
  cout << "inode_region_len " << super.inode_region_len << endl;
  cout << "num_inodes " << super.num_inodes << endl;
  cout << "data_region_addr " << super.data_region_addr << endl;
  cout << "data_region_len " << super.data_region_len << endl;
  cout << "num_data " << super.num_data << endl;
  cout << endl;

  cout << "Inode bitmap" << endl;
  unsigned char *inodeBitmap = new unsigned char[super.inode_bitmap_len * UFS_BLOCK_SIZE];
  fileSystem.readInodeBitmap(&super, inodeBitmap);
  for (int i = 0; i < (super.num_inodes + 7) / 8; i++) {
    cout << (unsigned int) inodeBitmap[i] << " ";
  }
  delete[] inodeBitmap;
  cout << endl << endl;

  cout << "Data bitmap" << endl;
  unsigned char *dataBitmap = new unsigned char[super.data_bitmap_len * UFS_BLOCK_SIZE];
  fileSystem.readDataBitmap(&super, dataBitmap);
  for (int i = 0; i < (super.num_data + 7) / 8; i++) {
    cout << (unsigned int) dataBitmap[i] << " ";
  }
  delete[] dataBitmap;
  cout << endl;
  
  return 0;
}
