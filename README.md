# Operating Systems

Coursework and study materials for **UC Davis ECS 150 — Operating Systems, Fall 2026**, together with a collection of **CS162-based lecture notes and exercises**.

This repository brings together programming projects, topic-by-topic explanations, worked exercises, course slides, and exam preparation. Official course materials, personal answers, and AI-generated practice are identified separately below.

## Where to start

| I want to… | Start here |
| --- | --- |
| Learn or review an OS topic | [Lecture index](lectures/README.md) |
| Work through exercises with the lectures | [Exercise booklet](exercise/practice.md) · [Printable PDF](exercise/practice.pdf) |
| Prepare for an ECS 150 exam | [Exam materials](#exams) |
| Read or run the programming projects | [Coursework guide](ecs150-coursework/README.md) |
| Find the ECS 150 presentation slides | [Slides](slides/) |
| Read the CS162 reference notes | [CS162 PDF notes](<notes/CS 162 Operating Systems.pdf>) |

## Repository layout

```text
.
├── ecs150-coursework/   Four C++ programming projects and their assignment guides
├── exams/              Past papers, submitted exams, graded copies, and practice sets
├── exercise/           Exercises and worked answers for the 24 study lectures
├── lectures/           Topic-based Markdown lecture notes and a full lecture index
├── notes/              CS162 reference notes in PDF format
└── slides/             ECS 150 course slides in PDF format
```

## Lectures

The [lectures folder](lectures/README.md) contains **24 Markdown lectures** with explanations, worked traces, examples, and links to the corresponding exercises. Its README provides a complete index; individual lectures include previous/next navigation.

| Lectures | Topics |
| --- | --- |
| 01–02 | Execution model, system calls, processes, and Unix process APIs |
| 03–05 | Race conditions, locks, condition variables, semaphores, and synchronization policies |
| 06–09 | CPU scheduling, fairness, deadlock, prevention, and avoidance |
| 10–15 | Address spaces, paging, TLBs, page tables, demand paging, replacement, and shared memory |
| 16–17 | I/O, device interaction, storage, SSDs, and RAID |
| 18–20 | File-system interfaces, implementation, journaling, and crash consistency |
| 21–24 | Networking, RPC, distributed failures, protection, and integrated review |

These are independent study notes drawing on CS162 and standard OS concepts. Their numbering follows this collection's topic order and **does not match the ECS 150 slide numbers**. Sources and further reading are collected in [REFERENCES.md](lectures/REFERENCES.md).

## Exercises

The folder is named [`exercise/`](exercise/), in the singular. It contains three versions of the lecture exercise collection:

| File | What it contains |
| --- | --- |
| [practice.md](exercise/practice.md) | The main, formatted booklet: questions and worked answers organized by Lesson 01–24 |
| [practice.pdf](exercise/practice.pdf) | A printable PDF version of the booklet |
| [practice_raw.md](exercise/practice_raw.md) | The earlier answer draft, retained for reference |

For regular study, use `practice.md` alongside the matching lecture number. The raw draft is an archive rather than the main reading version.

## Exams

The [`exams/`](exams/) folder separates past papers, official practice material, additional practice, and the exams submitted during Fall 2026.

### Past midterms

| Exam | Question paper | Personal answers |
| --- | --- | --- |
| Spring 2024 | [PDF](<exams/ECS 150 Midterm Spring 24.docx.pdf>) | [Markdown](<exams/ECS 150 Midterm Spring 24.md>) |
| Winter 2025 | [PDF](<exams/ECS 150 Midterm Winter 25.docx.pdf>) | [Markdown](<exams/ECS 150 Midterm Winter 25.md>) |

### Official practice final

- [ECS 150 Practice Final — Fall 2026: question paper](<exams/ECS 150 Practice Final Fall 26.pdf>)
- [Personal answers to the practice final](<exams/ECS 150 Practice Final Fall 26.md>)

### Additional final practice

The four **AI-generated sets** contain both questions and personal answers. Each covers Q3–Q5: synchronization programming, file-system programming, and conceptual reasoning. They use the official practice final as a format reference and are **not official course papers or answer keys**.

| Set | Q3: Synchronization | Q4: File systems |
| --- | --- | --- |
| [Set A](<exams/ECS 150 Practice Final Fall 26 - AI-Generated Set A.md>) | Synchronous conversion service | Reading through an on-disk index block |
| [Set B](<exams/ECS 150 Practice Final Fall 26 - AI-Generated Set B.md>) | Batched access to a testing chamber | Rebuilding a data-block bitmap |
| [Set C](<exams/ECS 150 Practice Final Fall 26 - AI-Generated Set C.md>) | Closing a bounded buffer | Overwriting part of an existing file |
| [Set D](<exams/ECS 150 Practice Final Fall 26 - AI-Generated Set D.md>) | FIFO allocation of multiple resources | Renaming a directory entry in place |

Each set also includes Q5 conceptual questions. The suggested duration is 60 minutes for the three questions, totaling 70 points.

### Submitted and graded exams

| Fall 2026 exam | Original submitted paper | Graded copy |
| --- | --- | --- |
| Midterm | [Formal PDF](<exams/ECS 150 Midterm Fall 26 Formal.pdf>) | [Graded PDF](<exams/ECS 150 Midterm Fall 26 Graded.pdf>) |
| Final | [Formal PDF](<exams/ECS 150 Final Fall 26 Formal.pdf>) | [Graded PDF](<exams/ECS 150 Final Fall 26 Graded.pdf>) |

`Formal` identifies the original submitted exam, including handwritten answers; it does not mean a blank question paper. `Graded` identifies the copy with grading feedback. Markdown answer files elsewhere in this folder are personal solutions rather than official answer keys.

[Final exam correction note](<exams/ECS 150 Final Fall 26 - Corrections.md>) explains the two-point deduction in Q4 and provides corrected `truncate` pseudocode.

## Programming projects

The [`ecs150-coursework/`](ecs150-coursework/README.md) folder contains four completed programming projects, along with the supplied frameworks, assignment specifications, and test resources.

| Project | Main concepts | Implementation entry points |
| --- | --- | --- |
| [1 — Unix Utilities](ecs150-coursework/project1/README.md) | File descriptors, system-call I/O, text processing, and compression | `wcat.cpp`, `wgrep.cpp`, `wzip.cpp`, `wunzip.cpp` |
| [2 — Unix Shell](ecs150-coursework/project2/README.md) | Process creation, execution, waiting, redirection, and parallel commands | [wish.cpp](ecs150-coursework/project2/wish.cpp) |
| [3 — Concurrent Web Server](ecs150-coursework/project3/README.md) | Worker threads, a bounded request queue, synchronization, and path validation | [gunrock.cpp](ecs150-coursework/project3/gunrock.cpp), [FileService.cpp](ecs150-coursework/project3/FileService.cpp) |
| [4 — Distributed File System](ecs150-coursework/project4/README.md) | On-disk structures, inodes, allocation bitmaps, file-system utilities, and HTTP file access | [LocalFileSystem.cpp](ecs150-coursework/project4/gunrock_web/LocalFileSystem.cpp), [DistributedFileSystemService.cpp](ecs150-coursework/project4/gunrock_web/DistributedFileSystemService.cpp), and `ds3*.cpp` |

Use each project's README for its specification and build/test instructions. Those documents describe the original assignments; the source files contain the completed implementations. The coursework guide also explains the supplied VS Code and Docker development environment.

## Slides and PDF notes

- [`slides/`](slides/) contains the ECS 150 slides, from introductory OS concepts through networking and the Project 4 overview. The numbering intentionally skips **09** and **10**: session **09 was the midterm exam**, and session **10 was the midterm solutions review**. Neither session has a separate slide PDF; the gap does not indicate missing course content.
- [`notes/`](notes/) contains the CS162 reference PDF. It complements the Markdown lectures and their exercise booklet.

The CS162 PDF is tracked with **Git LFS**. After cloning, use `git lfs pull` with Git LFS installed if that file appears as a small text pointer instead of the actual PDF.
