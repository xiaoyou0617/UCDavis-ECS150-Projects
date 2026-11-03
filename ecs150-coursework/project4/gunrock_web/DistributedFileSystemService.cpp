#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sstream>
#include <iostream>
#include <map>
#include <string>
#include <algorithm>
#include <vector>

#include "DistributedFileSystemService.h"
#include "ClientError.h"
#include "ufs.h"
#include "WwwFormEncodedDict.h"

using namespace std;

DistributedFileSystemService::DistributedFileSystemService(string diskFile) : HttpService("/ds3/") {
  this->fileSystem = new LocalFileSystem(new Disk(diskFile, UFS_BLOCK_SIZE));
}  

void DistributedFileSystemService::get(HTTPRequest *request, HTTPResponse *response) {
  string path = request->getPath();
  if (path.size() < 5) {
    throw ClientError::badRequest();
  }

  path = path.substr(5); // get rid of the '/ds3/' prefix of `path`
  vector<string> names = StringUtils::split(path, '/');

  int current_inode = 0;
  int status;
  inode_t inode;
  for (size_t i = 0; i < names.size(); i++) {
    status = fileSystem->lookup(current_inode, names[i]);

    if (status == -ENOTFOUND) {
      throw ClientError::notFound();
    }

    if (status < 0) {
      throw ClientError::badRequest();
    }

    current_inode = status;
  }

  status = this->fileSystem->stat(current_inode, &inode);
  if (status < 0) {
    throw ClientError::badRequest();
  }

  if (inode.type == UFS_REGULAR_FILE) {
    char *buf = new char[inode.size];
    status = this->fileSystem->read(current_inode, buf, inode.size);
    if (status < 0) {
      delete[] buf;
      throw ClientError::badRequest();
    }
    response->setBody(string(buf, inode.size));
    delete[] buf;
  } else {
    vector<dir_ent_t> entries(inode.size / sizeof(dir_ent_t));
    status = this->fileSystem->read(current_inode, entries.data(), inode.size);
    if (status != inode.size) {
      throw ClientError::badRequest();
    }

    // Ignore unused slots before comparing names
    vector<dir_ent_t> new_entries;
    for (const auto& entry : entries) {
        if (entry.inum >= 0 && string(entry.name) != "." && string(entry.name) != "..") {
            new_entries.push_back(entry);
        }
    }

    entries.swap(new_entries);

    vector<string> reply;
    for (dir_ent_t& entry: entries) {
      int child_inode = entry.inum;

      status = this->fileSystem->stat(child_inode, &inode);
      if (status < 0) {
        throw ClientError::badRequest();
      }

      if (inode.type == UFS_DIRECTORY) {
        reply.push_back((string)entry.name + "/");
      } else {
        reply.push_back((string)entry.name);
      }
    }

    sort(reply.begin(), reply.end());

    string body;
    for (size_t i = 0; i < reply.size(); i++) {
      body += reply[i] + "\n";
    }

    response->setBody(body);
  }
}

void DistributedFileSystemService::put(HTTPRequest *request, HTTPResponse *response) {
  string path = request->getPath();
  if (path.size() < 5) {
    throw ClientError::badRequest();
  }

  path = path.substr(5); // get rid of the '/ds3/' prefix of `path`
  vector<string> names = StringUtils::split(path, '/');
  if (names.empty()) {
    throw ClientError::badRequest();
  }

  fileSystem->disk->beginTransaction();

  int current_inode = 0;
  int status;
  inode_t inode;
  for (size_t i = 0; i < names.size() - 1; i++) {
    status = fileSystem->lookup(current_inode, names[i]);

    if (status == -ENOTFOUND) {
      status = fileSystem->create(current_inode, UFS_DIRECTORY, names[i]);
      if (status == -ENOTENOUGHSPACE) {
        fileSystem->disk->rollback();
        throw ClientError::insufficientStorage();
      } else if (status < 0) {
        fileSystem->disk->rollback();
        throw ClientError::badRequest();
      }
    } else if (status < 0) {
      fileSystem->disk->rollback();
      throw ClientError::badRequest();
    }

    current_inode = status;

    status = this->fileSystem->stat(current_inode, &inode);
    if (status < 0) {
      fileSystem->disk->rollback();
      throw ClientError::badRequest();
    } else if (inode.type == UFS_REGULAR_FILE) {
      fileSystem->disk->rollback();
      throw ClientError::conflict();
    }
  }

  status = fileSystem->lookup(current_inode, names[names.size() - 1]);

  if (status == -ENOTFOUND) {
    status = fileSystem->create(current_inode, UFS_REGULAR_FILE, names[names.size() - 1]);
    if (status == -ENOTENOUGHSPACE) {
      fileSystem->disk->rollback();
      throw ClientError::insufficientStorage();
    } else if (status < 0) {
      fileSystem->disk->rollback();
      throw ClientError::badRequest();
    }
  } else if (status < 0) {
    fileSystem->disk->rollback();
    throw ClientError::badRequest();
  }

  current_inode = status;

  status = this->fileSystem->stat(current_inode, &inode);
  if (status < 0) {
    fileSystem->disk->rollback();
    throw ClientError::badRequest();
  } else if (inode.type == UFS_DIRECTORY) {
    fileSystem->disk->rollback();
    throw ClientError::badRequest();
  }

  string body = request->getBody();
  status = this->fileSystem->write(current_inode, body.data(), body.size());
  if (status < 0) {
    fileSystem->disk->rollback();
    throw ClientError::badRequest();
  } else if ((size_t)status != body.size()) {
    fileSystem->disk->rollback();
    throw ClientError::insufficientStorage();
  }

  fileSystem->disk->commit();
  response->setBody("");
}

void DistributedFileSystemService::del(HTTPRequest *request, HTTPResponse *response) {
  string path = request->getPath();
  if (path.size() < 5) {
    throw ClientError::badRequest();
  }

  path = path.substr(5); // get rid of the '/ds3/' prefix of `path`
  vector<string> names = StringUtils::split(path, '/');
  if (names.empty()) {
    throw ClientError::badRequest();
  }

  int current_inode = 0;
  int status;
  for (size_t i = 0; i < names.size() - 1; i++) {
    status = fileSystem->lookup(current_inode, names[i]);
    if (status == -ENOTFOUND) {
      throw ClientError::notFound();
    } else if (status < 0) {
      throw ClientError::badRequest();
    }

    current_inode = status;
  }

  // unlink() treats a missing entry as success, but the HTTP API requires 404.
  status = fileSystem->lookup(current_inode, names[names.size() - 1]);
  if (status == -ENOTFOUND) {
    throw ClientError::notFound();
  } else if (status < 0) {
    throw ClientError::badRequest();
  }

  fileSystem->disk->beginTransaction();
  status = fileSystem->unlink(current_inode, names[names.size() - 1]);
  if (status < 0) {
    fileSystem->disk->rollback();
    throw ClientError::badRequest();
  }

  fileSystem->disk->commit();
  response->setBody("");
}
