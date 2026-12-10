# Project-2_Enhanced_Directory_Explorer tumls

# **1. Overview**

In this project, you will develop a Linux utility called tumls.

While a previous project focused on reading the contents of a file, **tumls** focuses on the file **metadata**: the information the operating system stores about the file itself, such as its type, size, and permissions. 

This program will be used from the Linux command line.

**2. Objectives**

tumls is a file listing program. The programs behavior is similar to the actions of the Linux ls application. There are no command line options for the program. The actions of tumls are detailed in Functional Details section.

* **Metadata Extraction**: Use the stat() system call to retrieve file information from the kernel
* **Directory Traversal**: Master the use of opendir() and readdir() to iterate through folder contents.
* **Bitwise Manipulation**: Learn to decode the st_mode field in the stat structure to identify file types and permissions (see macros S_ISDIR, S_IRUSER, etc.).
* **Incremental Development**: Practice building your code in small, working pieces.
⠀
**3. Functional Details**

Your program must handle the following command-line behaviors:

* **No Arguments**: Print the names and metadata (type, permissions, size) of all entries in the **current directory**.
* **One Argument (Directory Path)**:
  1. List the metadata for all files/directories inside the specified directory path.
  2. Identify directories by prefixing them with [DIR].
  3. Follow this by listing the contents of the **current directory** where the command was executed.
⠀
**Error Handling**: If the program fails to open or scan a directory, it must print "tumls: cannot open directory" and exit with status code **1**. 

Otherwise, it should exit with status **0**.

·      Your utility program, when given a directory path, prints:

1. File Type: (e.g., [DIR] for directory, or [FILE] for regular file).

2. Permissions: The "rwx" (read, write, execute) strings for user, group, and others.

3. File Size: Displayed in bytes

4. Filename: The name of the entry

### **Sample Outputs**

prompt> ./tumls ./docs

[[./docs]]

[DIR] rwxr-xr-x 4096 .

[DIR] rwxr-xr-x 4096 ..

[FILE] rw-r--r-- 12540 manual.pdf

[FILE] rw------- 820 todo.txt

[DIR] rwxr-x--- 4096 images

Listing: current directory

[FILE] rwxr-xr-x 16384 tumls

[FILE] rw-r--r-- 4102 tumls.c

[FILE] rw-r--r-- 256 Makefile

[DIR] rwxr-xr-x 4096 docs

[FILE] rw-r--r-- 1024 test_data.bin

prompt> ./tumls

[FILE] rwxr-xr-x 16384 tumls

[FILE] rw-r--r-- 4102 tumls.c

[FILE] rw-r--r-- 256 Makefile

[DIR] rwxr-xr-x 4096 docs

[FILE] rw-r--r-- 1024 test_data.bin

prompt> ./tumls /root //Accessing a non-existent or inaccessible directory

tumls: cannot open directory

**4. Technical Requirements**

* **Source File**: You will create a single source file named tumls.c.
* **Compilation**: The project must compile successfully with the -Wall and -Werror flags
* **System Calls**: You are expected to use stat(), opendir(), readdir(), and closedir().
* **Data Structures**: You will interact with the stat struct and the dirent structure  

**Hints and Common Pitfalls**  

**a. The Path Construction Trap**
A common mistake when listing a directory other than the current one is passing only the filename to stat().  
* **The Issue**: If you are scanning /home/user/bin, readdir() will return a filename like [script.sh](https://script.sh). If you call stat("[script.sh](https://script.sh)"), it will fail because [script.sh](https://script.sh) is not in your current directory.
* **The Fix**: You must concatenate the directory path and the filename (e.g., /home/user/bin/[script.sh](https://script.sh)) before calling stat().

**b. Decoding st_mode**

The st_mode field is a bitmask.

* **Hint**: Use the system-defined macros provided in <sys/stat.h>. For example, S_ISDIR(st_mode) returns true if the entry is a directory.
* **Permissions**: To check for "User Read" permissions, use the bitwise AND operator: (st_mode & S_IRUSR).
⠀
**3. Handling . and ..**

Every Linux directory contains two special entries: . (the directory itself) and .. (the parent directory).

* **Pitfall**: If you are not careful, your program might accidentally enter an infinite loop if you were implementing a recursive search (though not required here). Be aware of these entries when formatting your output.
⠀
**4.****Issues with Other File Types**

There are file types that are neither regular files nor directories. These are sockets, pipes, and block devices that we will study later. These will appear in directories like /dev. Display these with a [FILE] prefix for simplicity.

**5. Memory Management**

* **Hint**: Be sure you understand the functions you use that may allocate memory. So if a function does allocate memory,  you may have to use free() to return the memory if the function does not, to avoid memory leaks.
* **Note**: In C, always check if your function calls (like opendir) succeeded by checking for NULL or -1.

**6. Proper Error Messages**

The requirements for error messages in systems programming are often very strict.

Ensure your error output matches the specified string "tumls: cannot open directory" exactly.

## **tumls Testing**

You should create these specific scenarios in your environment to verify your implementation.

### **1. The Standard Case: Current Directory**

* **Command**: ./tumls
* **Setup**: Ensure the current directory contains at least one C file, one header file, and the tumls binary.
* **Expected Output**: A list showing all files in the current directory with [FILE] prefixes, correct byte sizes, and "rwx" permissions.

### **2. The Argument Case: Specific Path**

* **Command**: ./tumls /usr/include
* **Setup**: Target a standard system directory known to have many header files.
* **Expected Output**:
  1. A list of all headers in /usr/include with their metadata.
  2. Followed by a second list showing the contents of the **current directory**.
  3. If the specified path resolves to the current directory, both listings should still be printed.
* For this project, use `stat()` for all entries. Symbolic links should be reported using the ~metadata of their target file~. [be sure to understand the difference between stat() and lstat() with regard to symbolic links]

### **3. The Empty Directory Case**

* **Command**: ./tumls ./empty_test
* **Setup**: mkdir empty_test
* **Expected Output**: The program should only print the current directory list (since the target is empty) and show just the . and .. entries. [Note: Even an 'empty' directory will contain . and .. entries. Your program should display these. The directory created with mkdir empty_test should show exactly two entries: . and .. ].
⠀
It should **not** crash. 

### **4. The Permissions & Binary Case**

* **Command**: ./tumls
* **Setup**: Use chmod 777 on one file and chmod 400 on another.
⠀
Include a non-text file (like an image or the tumls binary itself).

* **Expected Output**: The program must correctly display the different permission strings and handle the binary files without error, just as tucat was required to do.
⠀
### **5. The Error Case: Invalid Directory**

* **Command**: ./tumls /root (or any non-existent path)
* **Expected Output**:
  * The exact message: tumls: cannot open directory
  * Exit Status: 1 (Verify with echo $?).
⠀
## **Final Submission Checklist**

Before you submit your project to for grading, ensure you can check off every item on this list. Failure to meet these basic requirements may result in a point deductions. Remember: You must upload a zip file of ypur complete program and documentation to the Canvas Project 2. The last Canvas submission before the project deadline is the one graded and to be used in the demo with the TA.

### **1. File Inventory**

- [ ] **tumls.c**: Your primary source file containing the main() function and logic.
- [ ] **Makefile**: A file that automates your compilation process.
- [ ] **Include Files**: Any .h files if you have modularized your code.
⠀
### **2. Compilation and Standards**

- [ ] **Flag Verification**: Your Makefile must use the -Wall and -Werror flags.
- [ ] **Zero Warnings**: The program must compile without a single warning or error.
- [ ] **Executable Name**: The resulting binary must be named exactly tumls.
⠀
### **3. Functional Requirements**

- [ ] **Zero Arguments**: Running ./tumls correctly lists the current directory.
- [ ] **One Argument**: Running ./tumls [dir] lists the target directory AND the current directory.
- [ ] **Metadata Display**: Every entry shows the type (File vs. Dir), the permissions (rwx), and the size in bytes.
- [ ] **Directory Indicator**: Directories are clearly marked with a prefix like -> or [DIR].
⠀
### **4. Robustness and Error Handling**

- [ ] **Invalid Paths**: If you provide a path that doesn't exist, the program prints "tumls: cannot open directory" and exits with status 1.
- [ ] **Success Status**: In all non-error cases, the program returns/exits with status 0.
- [ ] **Resource Management**: Every opendir() call has a corresponding closedir() call to prevent memory leaks.
- [ ] **System Call Checks**: You have checked the return values of stat(), opendir(), and readdir() to ensure they succeeded before using their data.
⠀
### **5. Documentation and Style**

- [ ] **Comments**: Your code is commented to explain complex logic, especially bitwise operations.
- [ ] **Formatting**: Your output is organized and easy to read, resembling the structure of professional Linux utilities.
⠀
