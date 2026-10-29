# ECS 150 Midterm Winter 25

Status: Completed.

### Q1

```
Thread A:                               Thread B:
Lock()
if (noMilk && noNote)
Leave note "I'm buying milk"
Unlock()
                                        Lock()
                                        check noMilk and find that noMilk = true
Buy milk
Add milk to refrigerator
Remove note
                                        check noNote and find that noNote = true
                                        Leave note "I'm buying milk"
                                        Unlock()
                                        Buy milk
                                        Add milk to refrigerator
                                        Remove note
```

this interleaving will cause too much milk in the refrigerator. 

---

### Q2

```
Parent starts
Child starts
Child prints again
Child print
Child prints again
Parent ends
```

---

### Q3

```c
int main(int argc, char *argv[]) { 
    if (argc != 3) { 
        cerr << “Usage: lsDirectoryPath grepKeyword” << endl; 
        return 1; 
    } 
    string lsDirectoryPath = string(argv[1]); 
    string grepKeyword = string(argv[2]);

    struct PipeFileDescriptor myPipe = pipe();

    int pid1 = fork();
    if (pid1 == 0) {
        dup2(myPipe.writeFd, STDOUT_FILENO);
        close(myPipe.readFd);
        close(myPipe.writeFd);
        char *lsArgs[] = {"ls", lsDriectoryPath, NULL};
        execvp("ls", lsArgs);
    }

    int pid2 = fork();
    if (pid2 == 0) {
        dup2(myPipe.readFd, STDIN_FILENO);
        close(myPipe.readFd);
        close(myPipe.writeFd);
        char *grepArgs[] = {"grep", grepKeyword, NULL};
        execvp("grep", grepArgs);
    }

    close(myPipe.readFd);
    close(myPipe.writeFd);

    wait(NULL);
    wait(NULL);

}
```

---

### Q4

```c
Jobs jobs;

mutex_t jobLock;
conditionVar_t changed;

int runningJobNum = 0;

void *jobThread(void *threadArg) {
    CompilationJob *job = (CompilationJob *)threadArg;

    acquire(&jobLock);

    while (!job->canCompile() || runningJobNum >= 4) {
        wait(&changed, &jobLock);
    }

    runningJobNum++;             // Reserve a compilation slot.
    release(&jobLock);

    compile(*job);               // No monitor lock is held here.
                                // The provided abstraction manages
                                // the job's completion state.

    acquire(&jobLock);
    runningJobNum--;             // Release the compilation slot.
    broadcast(&changed);
    release(&jobLock);

    return NULL;
}

int main(int argc, char *argv[]) {
    jobs = parseMakefile(argc, argv);

    int n = jobs.size();
    pthread_t tids[n];           // Array notation for exam pseudocode.

    for (int i = 0; i < n; i++) {
        acquire(&jobLock);
        CompilationJob *job = &jobs[i];
        release(&jobLock);

        pthread_create(&tids[i], NULL, jobThread, job);
    }

    for (int i = 0; i < n; i++) {
        pthread_join(tids[i], NULL);
    }

    cout << "All done" << endl;
    return 0;
}
```
