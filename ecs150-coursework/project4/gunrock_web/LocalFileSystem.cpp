#include <iostream>
#include <string>
#include <vector>
#include <assert.h>
#include <cstring>
#include <algorithm>

#include "LocalFileSystem.h"
#include "ufs.h"

using namespace std;



LocalFileSystem::LocalFileSystem(Disk *disk) {
  this->disk = disk;
}

void LocalFileSystem::readSuperBlock(super_t *super) {
  char buffer[UFS_BLOCK_SIZE];
  this->disk->readBlock(0, buffer);
  std::memcpy(super, buffer, sizeof(*super));

}

void LocalFileSystem::readInodeBitmap(super_t *super, unsigned char *inodeBitmap) {

  int inode_bitmap_addr = super->inode_bitmap_addr;
  int inode_bitmap_len = super->inode_bitmap_len;

  for (int i = 0; i < inode_bitmap_len; i++) {
    this->disk->readBlock(inode_bitmap_addr + i, inodeBitmap + i * UFS_BLOCK_SIZE);
  }

}

void LocalFileSystem::writeInodeBitmap(super_t *super, unsigned char *inodeBitmap) {

  int inode_bitmap_addr = super->inode_bitmap_addr;
  int inode_bitmap_len = super->inode_bitmap_len;

  for (int i = 0; i < inode_bitmap_len; i++) {
    this->disk->writeBlock(inode_bitmap_addr + i, inodeBitmap + i * UFS_BLOCK_SIZE);
  }

}

void LocalFileSystem::readDataBitmap(super_t *super, unsigned char *dataBitmap) {

  int data_bitmap_addr = super->data_bitmap_addr;
  int data_bitmap_len = super->data_bitmap_len;

  for (int i = 0; i < data_bitmap_len; i++) {
    this->disk->readBlock(data_bitmap_addr + i, dataBitmap + i * UFS_BLOCK_SIZE);
  }

}

void LocalFileSystem::writeDataBitmap(super_t *super, unsigned char *dataBitmap) {
  int data_bitmap_addr = super->data_bitmap_addr;
  int data_bitmap_len = super->data_bitmap_len;

  for (int i = 0; i < data_bitmap_len; i++) {
    this->disk->writeBlock(data_bitmap_addr + i, dataBitmap + i * UFS_BLOCK_SIZE);
  }

}

void LocalFileSystem::readInodeRegion(super_t *super, inode_t *inodes) {

  int inode_region_addr = super->inode_region_addr;
  int inode_region_len = super->inode_region_len;

  for (int i = 0; i < inode_region_len; i++) {
    this->disk->readBlock(inode_region_addr + i, (unsigned char*)inodes + i * UFS_BLOCK_SIZE);
  }

}

void LocalFileSystem::writeInodeRegion(super_t *super, inode_t *inodes) {

  int inode_region_addr = super->inode_region_addr;
  int inode_region_len = super->inode_region_len;

  for (int i = 0; i < inode_region_len; i++) {
    this->disk->writeBlock(inode_region_addr + i, (unsigned char*)inodes + i * UFS_BLOCK_SIZE);
  }

}

int LocalFileSystem::lookup(int parentInodeNumber, string name) {
  super_t* super = new super_t;
  readSuperBlock(super);

  unsigned char* inode_bitmap = new unsigned char[super->inode_bitmap_len * UFS_BLOCK_SIZE];
  this->readInodeBitmap(super, inode_bitmap);
  if (parentInodeNumber < 0 || parentInodeNumber >= super->num_inodes) {
    delete[] inode_bitmap;
    delete super;
    return -EINVALIDINODE;
  }

  // Each inode has one allocation bit, with the least significant bit first.
  int byte_index = parentInodeNumber / 8;
  int bit_index = parentInodeNumber % 8;
  if ((inode_bitmap[byte_index] & (1u << bit_index)) == 0) {
    delete[] inode_bitmap;
    delete super;
    return -EINVALIDINODE;
  }

  delete[] inode_bitmap;

  // Read the entire inode region, as required by the helper interface.
  inode_t* inodes = new inode_t[super->inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t)];
  this->readInodeRegion(super, inodes);

  inode_t* parentInode = inodes + parentInodeNumber;
  if (parentInode->type == UFS_REGULAR_FILE) {
    delete[] inodes;
    delete super;
    return -EINVALIDINODE;
  }

  int ent_per_block = UFS_BLOCK_SIZE / sizeof(dir_ent_t);
  int dir_ptr_count = (parentInode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  int tot_ent_count = parentInode->size / sizeof(dir_ent_t);

  dir_ent_t* dir_table = new dir_ent_t[ent_per_block];
  dir_ent_t* current_entry = nullptr;
  for (int dir_idx = 0; dir_idx < dir_ptr_count; dir_idx++) {
    int block_idx = parentInode->direct[dir_idx];
    this->disk->readBlock(block_idx, (unsigned char*)dir_table);

    for (int j = 0; j < ent_per_block; j++) {
      if (dir_idx * ent_per_block + j >= tot_ent_count) {
        // tranverse to the end of the directory file
        break;
      }

      current_entry = dir_table + j;
      if (current_entry->inum < 0) {
        continue;
      }
      if (std::string(current_entry->name) == name) {
        int inode_number = current_entry->inum;
        delete super;
        delete[] inodes;
        delete[] dir_table;
        return inode_number;
      }
    }
  }

  delete super;
  delete[] inodes;
  delete[] dir_table;
  return -ENOTFOUND;
}

int LocalFileSystem::stat(int inodeNumber, inode_t *inode) {
  super_t* super = new super_t;
  readSuperBlock(super);

  unsigned char* inode_bitmap = new unsigned char[super->inode_bitmap_len * UFS_BLOCK_SIZE];
  this->readInodeBitmap(super, inode_bitmap);
  if (inodeNumber < 0 || inodeNumber >= super->num_inodes) {
    delete[] inode_bitmap;
    delete super;
    return -EINVALIDINODE;
  }

  // Each inode has one allocation bit, with the least significant bit first.
  int byte_index = inodeNumber / 8;
  int bit_index = inodeNumber % 8;
  if ((inode_bitmap[byte_index] & (1u << bit_index)) == 0) {
    delete[] inode_bitmap;
    delete super;
    return -EINVALIDINODE;
  }

  delete[] inode_bitmap;

  inode_t* inodes = new inode_t[super->inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t)];
  this->readInodeRegion(super, inodes);

  inode_t* current_inode = inodes + inodeNumber;
  inode->type = current_inode->type;
  inode->size = current_inode->size;
  for (int i = 0; i < DIRECT_PTRS; i++) {
    inode->direct[i] = current_inode->direct[i];
  }

  delete[] inodes;
  delete super;
  return 0;
}

int LocalFileSystem::read(int inodeNumber, void *buffer, int size) {
  inode_t *inode = new inode_t;
  int status = this->stat(inodeNumber, inode);
  if (status < 0) {
    delete inode;
    return status;
  }

  if (size < 0) {
    delete inode;
    return -EINVALIDSIZE;
  }

  if (size > inode->size) {
    size = inode->size;
  }

  unsigned char *bytes = (unsigned char*)buffer;

  int block_num = (size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  for (int i = 0; i < block_num; i++) {
    if (i != block_num - 1) {
      this->disk->readBlock(inode->direct[i], bytes + i * UFS_BLOCK_SIZE);
    } else {
      unsigned char *temp_buf = new unsigned char[UFS_BLOCK_SIZE];
      this->disk->readBlock(inode->direct[i], temp_buf);
      memcpy(bytes + i * UFS_BLOCK_SIZE, temp_buf, min(UFS_BLOCK_SIZE, size - i * UFS_BLOCK_SIZE));
      delete[] temp_buf;
    }
  }

  delete inode;
  return size;
}

int LocalFileSystem::create(int parentInodeNumber, int type, string name) {
  if (name.empty() || name.size() >= DIR_ENT_NAME_SIZE ||
      name.find('/') != string::npos || name.find('\0') != string::npos) {
    return -EINVALIDNAME;
  }
  if (type != UFS_REGULAR_FILE && type != UFS_DIRECTORY) {
    return -EINVALIDTYPE;
  }

  inode_t parent_inode;
  int status = this->stat(parentInodeNumber, &parent_inode);
  if (status < 0 || parent_inode.type != UFS_DIRECTORY) {
    return -EINVALIDINODE;
  }

  int existing_inode_num = this->lookup(parentInodeNumber, name);
  if (existing_inode_num >= 0) {
    inode_t existing_inode;
    status = this->stat(existing_inode_num, &existing_inode);
    if (status < 0) {
      return -EINVALIDINODE;
    }
    if (existing_inode.type != type) {
      return -EINVALIDTYPE;
    }
    return existing_inode_num;
  }
  if (existing_inode_num != -ENOTFOUND) {
    return -EINVALIDINODE;
  }

  super_t *super = new super_t;
  this->readSuperBlock(super);
  unsigned char *inodeBitmap = new unsigned char[super->inode_bitmap_len * UFS_BLOCK_SIZE];
  this->readInodeBitmap(super, inodeBitmap);

  int new_inode_num = -1;
  for (int i = 0; i < super->num_inodes; i++) {
    int byte_idx = i / 8;
    int bit_idx = i % 8;
    if ((inodeBitmap[byte_idx] & (1u << bit_idx)) == 0) {
      new_inode_num = i;
      break;
    }
  }
  if (new_inode_num < 0) {
    delete[] inodeBitmap;
    delete super;
    return -ENOTENOUGHSPACE;
  }

  inode_t *inodes = new inode_t[super->inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t)];
  this->readInodeRegion(super, inodes);
  inode_t *parentInode = inodes + parentInodeNumber;
  int tot_ent_count = parentInode->size / sizeof(dir_ent_t);
  dir_ent_t *entries = new dir_ent_t[tot_ent_count + 1]();
  status = this->read(parentInodeNumber, entries, parentInode->size);
  if (status != parentInode->size) {
    delete[] entries;
    delete[] inodes;
    delete[] inodeBitmap;
    delete super;
    return -EINVALIDINODE;
  }

  // Reuse an unused directory slot; otherwise append one entry.
  int entry_idx = tot_ent_count;
  for (int i = 0; i < tot_ent_count; i++) {
    if (entries[i].inum < 0) {
      entry_idx = i;
      break;
    }
  }
  int parent_size = parentInode->size;
  if (entry_idx == tot_ent_count) {
    parent_size += sizeof(dir_ent_t);
  }
  if (parent_size > MAX_FILE_SIZE) {
    delete[] entries;
    delete[] inodes;
    delete[] inodeBitmap;
    delete super;
    return -ENOTENOUGHSPACE;
  }

  int original_block_num = (parentInode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  int new_block_num = (parent_size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  int needed_block_num = new_block_num - original_block_num;
  if (type == UFS_DIRECTORY) {
    needed_block_num++;
  }

  unsigned char *dataBitmap = new unsigned char[super->data_bitmap_len * UFS_BLOCK_SIZE];
  this->readDataBitmap(super, dataBitmap);
  vector<int> free_block_list;
  for (int i = 0; i < super->num_data && (int)free_block_list.size() < needed_block_num; i++) {
    int byte_idx = i / 8;
    int bit_idx = i % 8;
    if ((dataBitmap[byte_idx] & (1u << bit_idx)) == 0) {
      free_block_list.push_back(i);
    }
  }
  if ((int)free_block_list.size() < needed_block_num) {
    delete[] dataBitmap;
    delete[] entries;
    delete[] inodes;
    delete[] inodeBitmap;
    delete super;
    return -ENOTENOUGHSPACE;
  }

  // All resource checks have passed. Until here, the disk is unchanged.
  int byte_idx = new_inode_num / 8;
  int bit_idx = new_inode_num % 8;
  inodeBitmap[byte_idx] |= (unsigned char)(1u << bit_idx);
  inode_t *childInode = inodes + new_inode_num;
  std::memset(childInode, 0, sizeof(*childInode));
  childInode->type = type;

  int free_idx = 0;
  if (type == UFS_DIRECTORY) {
    int relative_idx = free_block_list[free_idx++];
    byte_idx = relative_idx / 8;
    bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] |= (unsigned char)(1u << bit_idx);
    childInode->direct[0] = super->data_region_addr + relative_idx;
    childInode->size = 2 * sizeof(dir_ent_t);
  }
  for (int i = original_block_num; i < new_block_num; i++) {
    int relative_idx = free_block_list[free_idx++];
    byte_idx = relative_idx / 8;
    bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] |= (unsigned char)(1u << bit_idx);
    parentInode->direct[i] = super->data_region_addr + relative_idx;
  }

  std::memset(entries + entry_idx, 0, sizeof(dir_ent_t));
  std::strcpy(entries[entry_idx].name, name.c_str());
  entries[entry_idx].inum = new_inode_num;
  parentInode->size = parent_size;

  if (type == UFS_DIRECTORY) {
    dir_ent_t *child_entries = new dir_ent_t[UFS_BLOCK_SIZE / sizeof(dir_ent_t)]();
    std::strcpy(child_entries[0].name, ".");
    child_entries[0].inum = new_inode_num;
    std::strcpy(child_entries[1].name, "..");
    child_entries[1].inum = parentInodeNumber;
    this->disk->writeBlock(childInode->direct[0], child_entries);
    delete[] child_entries;
  }

  for (int i = 0; i < new_block_num; i++) {
    if (i + 1 == new_block_num) {
      unsigned char *temp_buf = new unsigned char[UFS_BLOCK_SIZE]();
      memcpy(temp_buf, (unsigned char*)entries + i * UFS_BLOCK_SIZE,
             parent_size - i * UFS_BLOCK_SIZE);
      this->disk->writeBlock(parentInode->direct[i], temp_buf);
      delete[] temp_buf;
    } else {
      this->disk->writeBlock(parentInode->direct[i],
                             (unsigned char*)entries + i * UFS_BLOCK_SIZE);
    }
  }
  this->writeInodeBitmap(super, inodeBitmap);
  this->writeDataBitmap(super, dataBitmap);
  this->writeInodeRegion(super, inodes);

  delete[] dataBitmap;
  delete[] entries;
  delete[] inodes;
  delete[] inodeBitmap;
  delete super;
  return new_inode_num;
}

int LocalFileSystem::write(int inodeNumber, const void *buffer, int size) {
  inode_t *inode = new inode_t;
  int status = this->stat(inodeNumber, inode);
  if (status < 0) {
    delete inode;
    return status;
  }

  if (size < 0 || size > MAX_FILE_SIZE) {
    delete inode;
    return -EINVALIDSIZE;
  }
  if (inode->type != UFS_REGULAR_FILE) {
    delete inode;
    return -EINVALIDTYPE;
  }

  super_t *super = new super_t;
  this->readSuperBlock(super);
  unsigned char *dataBitmap = new unsigned char[super->data_bitmap_len * UFS_BLOCK_SIZE];
  this->readDataBitmap(super, dataBitmap);
  int original_block_num = (inode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  int new_block_num = (size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  int needed_block_num = max(0, new_block_num - original_block_num);

  // Bitmap positions are relative to the data region, not absolute disk addresses.
  vector<int> free_block_list;
  for (int i = 0; i < super->num_data && (int)free_block_list.size() < needed_block_num; i++) {
    int byte_idx = i / 8;
    int bit_idx = i % 8;
    if ((dataBitmap[byte_idx] & (1u << bit_idx)) == 0) {
      free_block_list.push_back(i);
    }
  }

  // Out of space is a successful short write, using the existing blocks too.
  int available_block_num = original_block_num + (int)free_block_list.size();
  if (new_block_num > available_block_num) {
    new_block_num = available_block_num;
    size = min(size, new_block_num * UFS_BLOCK_SIZE);
  }

  // Retain the existing prefix. Allocate only growth and free only the surplus.
  for (int i = original_block_num; i < new_block_num; i++) {
    int relative_idx = free_block_list[i - original_block_num];
    int byte_idx = relative_idx / 8;
    int bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] |= (unsigned char)(1u << bit_idx);
    inode->direct[i] = super->data_region_addr + relative_idx;
  }
  for (int i = new_block_num; i < original_block_num; i++) {
    int relative_idx = inode->direct[i] - super->data_region_addr;
    int byte_idx = relative_idx / 8;
    int bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] &= (unsigned char)~(1u << bit_idx);
  }
  for (int i = new_block_num; i < DIRECT_PTRS; i++) {
    inode->direct[i] = 0;
  }
  inode->size = size;

  // The region helper writes the entire table, so replace just this entry in a
  // full copy instead of passing a pointer to one inode.
  inode_t *inodes = new inode_t[super->inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t)];
  this->readInodeRegion(super, inodes);
  inodes[inodeNumber] = *inode;

  for (int i = 0; i < new_block_num; i++) {
    int block_idx = inode->direct[i];
    if (i + 1 == new_block_num) {
      unsigned char *temp_buf = new unsigned char[UFS_BLOCK_SIZE]();
      memcpy(temp_buf, (unsigned char*)buffer + i * UFS_BLOCK_SIZE,
             size - i * UFS_BLOCK_SIZE);
      this->disk->writeBlock(block_idx, temp_buf);
      delete[] temp_buf;
    } else {
      this->disk->writeBlock(block_idx, (unsigned char*)buffer + i * UFS_BLOCK_SIZE);
    }
  }
  this->writeDataBitmap(super, dataBitmap);
  this->writeInodeRegion(super, inodes);

  delete[] inodes;
  delete[] dataBitmap;
  delete super;
  delete inode;
  return size;
}

int LocalFileSystem::unlink(int parentInodeNumber, string name) {
  if (name == "." || name == "..") {
    return -EUNLINKNOTALLOWED;
  }
  if (name.empty() || name.size() >= DIR_ENT_NAME_SIZE ||
      name.find('/') != string::npos || name.find('\0') != string::npos) {
    return -EINVALIDNAME;
  }

  inode_t parent_inode;
  int status = this->stat(parentInodeNumber, &parent_inode);
  if (status < 0 || parent_inode.type != UFS_DIRECTORY) {
    return -EINVALIDINODE;
  }
  int inodeNumber = this->lookup(parentInodeNumber, name);
  if (inodeNumber == -ENOTFOUND) {
    return 0;
  }
  if (inodeNumber < 0) {
    return -EINVALIDINODE;
  }

  inode_t child_inode;
  status = this->stat(inodeNumber, &child_inode);
  if (status < 0) {
    return -EINVALIDINODE;
  }
  if (child_inode.type == UFS_DIRECTORY) {
    int child_ent_count = child_inode.size / sizeof(dir_ent_t);
    dir_ent_t *child_entries = new dir_ent_t[child_ent_count];
    status = this->read(inodeNumber, child_entries, child_inode.size);
    if (status != child_inode.size) {
      delete[] child_entries;
      return -EINVALIDINODE;
    }
    for (int i = 0; i < child_ent_count; i++) {
      if (child_entries[i].inum >= 0 &&
          std::string(child_entries[i].name) != "." &&
          std::string(child_entries[i].name) != "..") {
        delete[] child_entries;
        return -EDIRNOTEMPTY;
      }
    }
    delete[] child_entries;
  }

  super_t *super = new super_t;
  this->readSuperBlock(super);
  unsigned char *inodeBitmap = new unsigned char[super->inode_bitmap_len * UFS_BLOCK_SIZE];
  unsigned char *dataBitmap = new unsigned char[super->data_bitmap_len * UFS_BLOCK_SIZE];
  inode_t *inodes = new inode_t[super->inode_region_len * UFS_BLOCK_SIZE / sizeof(inode_t)];
  this->readInodeBitmap(super, inodeBitmap);
  this->readDataBitmap(super, dataBitmap);
  this->readInodeRegion(super, inodes);
  inode_t *parentInode = inodes + parentInodeNumber;
  inode_t *childInode = inodes + inodeNumber;

  int tot_ent_count = parentInode->size / sizeof(dir_ent_t);
  dir_ent_t *entries = new dir_ent_t[tot_ent_count];
  status = this->read(parentInodeNumber, entries, parentInode->size);
  if (status != parentInode->size) {
    delete[] entries;
    delete[] inodes;
    delete[] dataBitmap;
    delete[] inodeBitmap;
    delete super;
    return -EINVALIDINODE;
  }

  int entry_idx = -1;
  for (int i = 0; i < tot_ent_count; i++) {
    if (entries[i].inum >= 0 && std::string(entries[i].name) == name) {
      entry_idx = i;
      break;
    }
  }
  if (entry_idx < 0) {
    delete[] entries;
    delete[] inodes;
    delete[] dataBitmap;
    delete[] inodeBitmap;
    delete super;
    return 0;
  }

  int child_block_num = (childInode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  for (int i = 0; i < child_block_num; i++) {
    int relative_idx = childInode->direct[i] - super->data_region_addr;
    int byte_idx = relative_idx / 8;
    int bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] &= (unsigned char)~(1u << bit_idx);
  }
  int byte_idx = inodeNumber / 8;
  int bit_idx = inodeNumber % 8;
  inodeBitmap[byte_idx] &= (unsigned char)~(1u << bit_idx);
  std::memset(childInode, 0, sizeof(*childInode));

  // Shift the following entries left, keeping their order.
  for (int i = entry_idx + 1; i < tot_ent_count; i++) {
    entries[i - 1] = entries[i];
  }
  int original_block_num = (parentInode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  parentInode->size -= sizeof(dir_ent_t);
  int new_block_num = (parentInode->size + UFS_BLOCK_SIZE - 1) / UFS_BLOCK_SIZE;
  for (int i = new_block_num; i < original_block_num; i++) {
    int relative_idx = parentInode->direct[i] - super->data_region_addr;
    byte_idx = relative_idx / 8;
    bit_idx = relative_idx % 8;
    dataBitmap[byte_idx] &= (unsigned char)~(1u << bit_idx);
  }
  for (int i = new_block_num; i < DIRECT_PTRS; i++) {
    parentInode->direct[i] = 0;
  }

  for (int i = 0; i < new_block_num; i++) {
    if (i + 1 == new_block_num) {
      unsigned char *temp_buf = new unsigned char[UFS_BLOCK_SIZE]();
      memcpy(temp_buf, (unsigned char*)entries + i * UFS_BLOCK_SIZE,
             parentInode->size - i * UFS_BLOCK_SIZE);
      this->disk->writeBlock(parentInode->direct[i], temp_buf);
      delete[] temp_buf;
    } else {
      this->disk->writeBlock(parentInode->direct[i],
                             (unsigned char*)entries + i * UFS_BLOCK_SIZE);
    }
  }
  this->writeInodeBitmap(super, inodeBitmap);
  this->writeDataBitmap(super, dataBitmap);
  this->writeInodeRegion(super, inodes);

  delete[] entries;
  delete[] inodes;
  delete[] dataBitmap;
  delete[] inodeBitmap;
  delete super;
  return 0;
}
