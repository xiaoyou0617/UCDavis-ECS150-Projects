# ECS 150 Midterm Winter 25

### Q1

An interleaving for one error:

```
// initially there are two threads, T1 and T2;
// T1 is referring to the shared_buffer while T2 is not.

T1: call decrement_ref()
T1: buf->ref_count--;            // ref_count change from 1 to 0
T1: if (buf->ref_count == 0)     // the condition is true, enter the body
T2: call increment_ref()
T2: buf->ref_count++;            // T2 starts referencing the shared buffer
T1: delete[] buf->data;
T1: delete buf;
```

the error caused by interleaving: 

a thread may delete the shared buffer and free its memory while another thread starts referencing it.

---

### Q2

the output of this code: 

```
Final value: 30
```

the flow of data between processes:

Parent Process: write the integer value of `10` into pipe1

Child Process 1: read the integer value of `10` from pipe1

Child Process 1: add `5` to `10` and then pass the result `15` to pipe2

Child Process 2: read the integer value of `15` from pipe2

finally, output value is `y * 2 = 30` 

---

### Q3

```c
int main(int argc, char *argv[]) {
    if (argc != 3) {
        cerr << "Usage: lsFIleName psFileName" << endl;
        return 1;
    }
    string lsFileName = string(argv[1]);
    string psFileName = string(argv[2]);

    int pid1 = fork();
    if (pid1 == 0) {
        int fd = open(lsFileName, O_WRONLY | O_CREAT | O_TRUNC);
        dup2(fd, 1);
        close(fd);
        char *lsargv[] = {"ls", "-l", NULL};

        execvp("ls", lsargv);
    }

    int pid2 = fork();
    if (pid2 == 0) {
        int fd = open(psFileName, O_WRONLY);
        dup2(fd, 1);
        close(fd);
        char *psargv[] = {"ps", "-e", NULL};

        execvp("ps", psargv);
    }

    waitpid(pid1, NULL, 0);
    waitpid(pid2, NULL, 0);
    int fd = open(lsFileName, O_RDONLY | O_CREAT | O_TRUNC);
    char buf[4096];
    int rd;

    while ((rd = read(fd, buf, 4096)) > 0) {
        write(1, buf, rd);
    }
    close(fd);

    fd = open(psFileName, O_RDONLY);
    while ((rd = read(fd, buf, 4096)) > 0) {
        write(1, buf, rd);
    }
    close(fd);

    exit(0);

}
```

---

### Q4

```c
#define UCDAVIS 0
#define SAC_STATE 1

struct ToiletState {
    int school; 
    int studentNumber;
};

struct ToiletState state; // this struct is public to all threads

Mutex_t stateLock;
ConditonalVar_t cv;

void student(int school) {

    acquire(&stateLock);
    while (state.school != school && state.studentNumber != 0) {
        wait(&cv, &stateLock);
    }

    if (state.studentNumber == 0) {
        state.school = school;
    }

    state.studentNumber++;
    release(&stateLock);

    useBathroom();

    acquire(&stateLock);
    state.studentNumber--;
    if (state.studentNumber == 0) {
        broadcast(&cv);
    }
    release(&stateLock);
}
```
