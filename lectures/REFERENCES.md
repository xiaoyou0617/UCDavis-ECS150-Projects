# Operating Systems References

Public course resources and system documentation for the concepts covered in these lectures.

## Course resources

- [Berkeley CS162](https://cs162.org/)
- [CS162 Files and I/O slides](https://cs162.org/static/lectures/4-1up.pdf)
- [CS162 protection slides](https://cs162.org/static/lectures/26.pdf)
- [CS162 directory project specification](https://cs162.org/static/proj/proj-filesys/docs/tasks/subdirectories/)
- [CS162 RPC lab](https://cs162.org/static/hw/lab-grpc-rs/)
- [MIT 6.824 RPC lab](https://pdos.csail.mit.edu/archive/6.824-2012/labs/lab-1.html)

## Files and persistence

- [`open(2)`](https://man7.org/linux/man-pages/man2/open.2.html) explains opening files, descriptor flags, and symlink restrictions.
- [`unlink(2)`](https://man7.org/linux/man-pages/man2/unlink.2.html) explains removing names and the lifetime of open files.
- [`symlink(7)`](https://man7.org/linux/man-pages/man7/symlink.7.html) describes symbolic links and path resolution.
- [`fsync(2)`](https://man7.org/linux/man-pages/man2/fsync.2.html) explains persistence of file data, metadata, and directory entries.
- [`rename(2)`](https://man7.org/linux/man-pages/man2/rename.2.html) describes pathname replacement and runtime atomicity.
- [Linux ext4 journal documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html) explains journal structure and recovery.

## Protection and delegation

- [`access(2)`](https://man7.org/linux/man-pages/man2/access.2.html) explains permission checks and warns about check-then-open races.
- [`unix(7)`](https://man7.org/linux/man-pages/man7/unix.7.html) describes Unix-domain sockets and descriptor passing.

## Related chapters

- [File system interface](lecture-18-file-system-interface.md)
- [File system implementation](lecture-19-file-system-implementation.md)
- [Crash consistency](lecture-20-crash-consistency.md)
- [RPC and distributed failure](lecture-22-rpc-and-distributed-failure.md)
- [Protection and security](lecture-23-protection-and-security.md)

[Lecture index](README.md)
