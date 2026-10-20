#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>

#include <iostream>
#include <map>
#include <string>

#include "FileService.h"

using namespace std;

FileService::FileService(string basedir) : HttpService("/") {
  while (endswith(basedir, "/")) {
    basedir = basedir.substr(0, basedir.length() - 1);
  }

  if (basedir.length() == 0) {
    cout << "invalid basedir" << endl;
    exit(1);
  }
  
  this->m_basedir = basedir;
}

FileService::~FileService(){

}

bool FileService::endswith(string str, string suffix) {
  size_t pos = str.rfind(suffix);
  return pos == (str.length() - suffix.length());
}

void FileService::get(HTTPRequest *request, HTTPResponse *response) {
  // Reject ".." before filesystem access, following the assignment's simple policy.
  // This is intentionally conservative: names such as "a..b" are also rejected.
  string requestPath = request->getPath();
  size_t requestPathLength = requestPath.size();

  for (size_t i = 0; i + 1 < requestPathLength; i++) {
    if (requestPath[i] == '.' && requestPath[i + 1] == '.') {
      response->setStatus(403);
      return;
    }
  }

  string path = this->m_basedir + requestPath;
  string fileContents = this->readFile(path);
  if (fileContents.size() == 0) {
    response->setStatus(403);
    return;
  } else {
    if (this->endswith(path, ".css")) {
      response->setContentType("text/css");
    } else if (this->endswith(path, ".js")) {
      response->setContentType("text/javascript");
    }
    response->setBody(fileContents);
  }
}

string FileService::readFile(string path) {
  int fd = open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    return "";
  }

  string result;
  int ret;
  char buffer[4096];
  while ((ret = read(fd, buffer, sizeof(buffer))) > 0) {
    result.append(buffer, ret);
  }

  close(fd);
  
  return result;
}

void FileService::head(HTTPRequest *request, HTTPResponse *response) {
  // HEAD uses GET's path validation and file handling, but sends no response body.
  this->get(request, response);
  response->setBody("");
}
