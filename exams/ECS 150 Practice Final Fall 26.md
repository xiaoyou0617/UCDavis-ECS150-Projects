# ECS 150 Practice Final Fall 26

## Question 1

(1). The error: Deadlock may emerge if two threads are holding their own locks while waiting for each other's lock.

(2). Show a thread interleaving which causes an error:

Suppose there are two lists pointed at by List* list_1, list_2. Two threads respectively executes `exchange(list_1, list_2, key_1)` and `exchange(list_2, list_1, key_2)`.

| phase | thread 1 | thread 2 | explanation |
|:---:|:---:|:---:|:---:|
| 1 | lock(source->list_lock) | - | the lock of list_1 is acquired by thread 1 |
| 2 | - | lock(source->list_lock) | the lock of list_2 is acquired by thread 2 |
| 3 | lock(destination->list_lock) | - | can not proceed because list_2's lock is occupied |
| 4 | - | lock(destination->list_lock) | can not proceed because list_1's lock is occupied |
| 5 | - | - | deadlock happens |


## Q2

(1). the all possible outputs for `Standard output`:

```
4
```

(2). the all possible outputs for `"test.txt" file`:

case 1:
```
1
2
3
```

case 2:
```
1
3
2
```

case 3:
```
3
1
2
```


## Q3

```cpp
const int MAX_CHAIRS;
queue_t questionQueue;
mutex_t queue_lock;
condvar_t wakeup_cv;
condvar_t prof_cv;
condvar_t finish_cv;
bool awake;
int p;

void goToOfficeHours(string question) {
    acquire(&queue_lock);
    if (questionQueue.size() == MAX_CHAIRS) {
        release(queue_lock);
        return;
    }

    questionQueue.push_back(question);
    if (questionQueue.size() == 1) {
        signal(&wakeup_cv);
    }

    while (questionQueue.front() != question || !awake || p != 0) {
        wait(&prof_cv, &queue_lock);
    }
    p++;
    awake = false;
    questionQueue.pop_front();
    release(&queue_lock);

    askQuestion(question);

    acquire(&queue_lock);
    p--
    signal(&finish_cv);
    release(&queue_lock);
}

void professor() {
    p = 0;
    while (true) {
        acquire(&queue_lock);
        while (questionQueue.size() == 0) {
            wait(&wakeup_cv, &queue_lock);
        }
        awake = true;
        release(&queue_lock);
        broadcast(prof_cv);

        answerQuestion();

        acquire(&queue_lock);
        while (p != 0) {
            wait(&finish_cv, &queue_lock);
        }
        release(&queue_lock);
    }
}
```

## Q4

```cpp
int read(inode_t inode, void *buffer, int bytesToRead) {
    if (bytesToRead > inode.size) {
        bytesToRead = inode.size;
    }

    file_block_t* buf = new file_block_t;
    int blocksToRead = (bytesToRead + BLOCK_DATA_SIZE - 1) / BLOCK_DATA_SIZE;
    int bytesOfLastBlock = bytesToRead - (blocksToRead - 1) * BLOCK_DATA_SIZE;
    int currentBlockNumber = inode.firstBlockNumber;
    int bufferOffset = 0;

    for (int i = 0; i < blocksToRead; i++) {
        if (i == blocksToRead - 1) {
            disk->readBlock(currentBlockNumber, (void*)buf);

            for (int j = 0; j < bytesOfLastBlock; j++) {
                ((char*)buffer)[bufferOffset] = buf->data[j];
                bufferOffset++;
            }

        } else {
            disk->readBlock(currentBlockNumber, (void*)buf);

            currentBlockNumber = buf->nextBlockNumber;
            for (int j = 0; j < BLOCK_DATA_SIZE; j++) {
                ((char*)buffer)[bufferOffset] = buf->data[j];
                bufferOffset++;
            }
        }
    }

    delete buf;
    return bytesToRead;
}

```

## Q5

(1).

senario 1: two threads modifying the same chain list (or other shared data structure).

senario 2: Committing a transaction in a journaling file system must be atomic: after a crash, recovery must treat the transaction as either committed or uncommitted, never partially committed.

(2).

piece 1: permissions (read/write/execution)

piece 2: the size of the file
