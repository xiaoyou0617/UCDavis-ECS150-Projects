# ECS 150 Final Fall 26 - Corrections

**Result:** 98/100 raw; 99.09/100 after the curve.

**Question reviewed:** Q4, File System: Truncate operation (28/30). All other questions received full credit.

This is a study correction, not an official answer key. The submitted answers and grading feedback remain in the [original exam](<ECS 150 Final Fall 26 Formal.pdf>) and [graded exam](<ECS 150 Final Fall 26 Graded.pdf>).

## Q4: What went wrong

The two-point deduction concerns the new direct block pointers when extending a file.

The submitted answer did assign the allocated block numbers to `curInode->direct[i]` **in memory**. However, it called `writeInodeRegion()` **before** the allocation loop and did not write the inode region again afterward. Consequently, the on-disk inode received the new file size but not the new block pointers.

Updating an inode in memory does not update its stored copy automatically. The allocation bitmap and inode must both be written back with their final values.

For example, extending a 4096-byte file to 4097 bytes requires a second block. If its allocation is recorded in the bitmap but its address is never persisted in `direct[1]`, the on-disk inode cannot correctly locate the new byte.

**Minimal correction:** move the extending branch's `writeInodeRegion()` call after the loop that fills in the new direct block pointers.

## Corrected answer

Implement `LocalFileSystem::truncate(inodeNumber, length)` so the file becomes exactly `length` bytes long. Shrinking frees unnecessary blocks; extending allocates additional blocks as needed. The exam permits garbage data in the extended part, so zero-filling is not required. Assume valid parameters and sufficient free space, as in the question.

The following uses the Project 4 block-number convention: bitmap entries are relative to the data region, while inode direct pointers contain absolute disk block numbers. The conversions are shown explicitly; the grading deduction above was for failing to persist the updated pointers.

```cpp
// C++-style pseudocode; buffer sizes are determined at runtime.
void LocalFileSystem::truncate(int inodeNumber, int length) {
    super_t super;
    readSuperBlock(&super);

    inode_t inodes[super.inode_region_len * UFS_BLOCK_SIZE
                   / sizeof(inode_t)];
    readInodeRegion(&super, inodes);
    inode_t *curInode = &inodes[inodeNumber];

    int blocksAssigned = (curInode->size + UFS_BLOCK_SIZE - 1)
                         / UFS_BLOCK_SIZE;
    int blocksNeeded = (length + UFS_BLOCK_SIZE - 1)
                       / UFS_BLOCK_SIZE;

    // The file size can change without changing the number of blocks.
    if (blocksAssigned == blocksNeeded) {
        curInode->size = length;
        writeInodeRegion(&super, inodes);
        return;
    }

    char bitmap[super.data_bitmap_len * UFS_BLOCK_SIZE];
    readDataBitmap(&super, bitmap);

    if (blocksAssigned > blocksNeeded) {
        for (int i = blocksNeeded; i < blocksAssigned; i++) {
            int entry = curInode->direct[i] - super.data_region_addr;
            clearBitmapEntry(bitmap, entry);
            curInode->direct[i] = 0;
        }
    } else {
        for (int i = blocksAssigned; i < blocksNeeded; i++) {
            int entry = allocateFreeEntry(bitmap, super.num_data);
            curInode->direct[i] = super.data_region_addr + entry;
        }
    }

    curInode->size = length;
    writeDataBitmap(&super, bitmap);

    // Persist the final inode, including every changed direct pointer.
    writeInodeRegion(&super, inodes);
}
```

`allocateFreeEntry()` already marks the returned bitmap entry as allocated, so the loop does not need to set that bit separately. Likewise, `clearBitmapEntry()` updates the in-memory bitmap; `writeDataBitmap()` persists those changes.

## Boundary checks

With a 4096-byte block size:

| Old size | New size | Required action |
| --- | --- | --- |
| 0 | 1 | Allocate one block, set `direct[0]`, and persist the inode |
| 4096 | 4097 | Allocate a second block and persist `direct[1]` |
| 8192 | 4096 | Free the second block and retain the first |
| 5000 | 6000 | Keep both blocks and update only the inode size |
| 5000 | 0 | Free both blocks and persist a zero-length inode |

The important distinction is between changing an in-memory structure and writing the completed structure back to disk. The final inode write must include both the new size and the new block mapping.

[Back to the repository guide](../README.md#exams)
