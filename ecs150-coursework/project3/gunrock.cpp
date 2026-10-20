#include <stdlib.h>
#include <unistd.h>
#include <assert.h>
#include <signal.h>
#include <fcntl.h>

#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <sstream>
#include <deque>

#include "HTTPRequest.h"
#include "HTTPResponse.h"
#include "HttpService.h"
#include "HttpUtils.h"
#include "FileService.h"
#include "MySocket.h"
#include "MyServerSocket.h"
#include "dthread.h"

using namespace std;

int PORT = 8080;
int THREAD_POOL_SIZE = 1;
size_t BUFFER_SIZE = 1;
string BASEDIR = "static";
string SCHEDALG = "FIFO";
string LOGFILE = "/dev/null";

/*
PSEUDO CODE for multithreading

deque<request> requestQueue
lock_t requestQueueLock
condVar_t not_empty_cv
condVar_t not_full_cv

--thread code--
while true:
  acquire(&requestQueueLock)
  while requestQueue.size()==0:
    wait(&not_empty_cv, &requestQueueLock)
  currentRequest = requestQueue.pop_front()
  release(&requestQueueLock)
  signal(&not_full_cv)
  handle(currentRequest)

--producer code--
while true:
  client = server->accept()
  acquire(&requestQueueLock)
  while requestQueue.size() >= BUFFER_SIZE:
    wait(&not_full_cv, &requestQueueLock)
  requestQueue.push_back(client)
  release(&requestQueueLock)
  signal(&not_empty_cv)


*/

vector<HttpService *> services;

// Accepted connections awaiting workers; every queue access holds requestQueueLock.
deque<MySocket*> requestQueue;
pthread_mutex_t requestQueueLock = PTHREAD_MUTEX_INITIALIZER;
// Wait predicates: queue nonempty for workers, queue below capacity for the producer.
pthread_cond_t not_empty_cv = PTHREAD_COND_INITIALIZER;
pthread_cond_t not_full_cv = PTHREAD_COND_INITIALIZER;

vector<pthread_t> threads;

HttpService *find_service(HTTPRequest *request) {
   // find a service that is registered for this path prefix
  for (unsigned int idx = 0; idx < services.size(); idx++) {
    if (request->getPath().find(services[idx]->pathPrefix()) == 0) {
      return services[idx];
    }
  }

  return NULL;
}


void invoke_service_method(HttpService *service, HTTPRequest *request, HTTPResponse *response) {
  stringstream payload;

  // invoke the service if we found one
  if (service == NULL) {
    // not found status
    response->setStatus(404);
  } else if (request->isHead()) {
    service->head(request, response);
  } else if (request->isGet()) {
    service->get(request, response);
  } else {
    // The server doesn't know about this method
    response->setStatus(501);
  }
}

void handle_request(MySocket *client) {
  HTTPRequest *request = new HTTPRequest(client, PORT);
  HTTPResponse *response = new HTTPResponse();
  stringstream payload;
  
  // read in the request
  bool readResult = false;
  try {
    payload << "client: " << (void *) client;
    sync_print("read_request_enter", payload.str());
    readResult = request->readRequest();
    sync_print("read_request_return", payload.str());
  } catch (...) {
    // swallow it
  }    
    
  if (!readResult) {
    // there was a problem reading in the request, bail
    delete response;
    delete request;
    sync_print("read_request_error", payload.str());
    return;
  }
  
  HttpService *service = find_service(request);
  invoke_service_method(service, request, response);

  // send data back to the client and clean up
  payload.str(""); payload.clear();
  payload << " RESPONSE " << response->getStatus() << " client: " << (void *) client;
  sync_print("write_response", payload.str());
  cout << payload.str() << endl;
  client->write(response->response());
    
  delete response;
  delete request;

  payload.str(""); payload.clear();
  payload << " client: " << (void *) client;
  sync_print("close_connection", payload.str());
  client->close();
  delete client;
}

void *worker(void*) {
  while (true) {
    dthread_mutex_lock(&requestQueueLock);

    // Recheck after waking: another worker may have taken the available connection.
    while (requestQueue.size() == 0) {
      dthread_cond_wait(&not_empty_cv, &requestQueueLock);
    }
    // FIFO removal transfers this connection to one worker only.
    MySocket *currentRequest = requestQueue.front();
    requestQueue.pop_front();

    dthread_mutex_unlock(&requestQueueLock);

    // Notify the producer of a freed slot; slow request I/O stays outside the lock.
    dthread_cond_signal(&not_full_cv);
    handle_request(currentRequest);

  }
}

int main(int argc, char *argv[]) {

  signal(SIGPIPE, SIG_IGN);
  int option;

  while ((option = getopt(argc, argv, "d:p:t:b:s:l:")) != -1) {
    switch (option) {
    case 'd':
      BASEDIR = string(optarg);
      break;
    case 'p':
      PORT = atoi(optarg);
      break;
    case 't':
      THREAD_POOL_SIZE = atoi(optarg);
      break;
    case 'b':
      BUFFER_SIZE = atoi(optarg);
      break;
    case 's':
      SCHEDALG = string(optarg);
      break;
    case 'l':
      LOGFILE = string(optarg);
      break;
    default:
      cerr<< "usage: " << argv[0] << " [-p port] [-t threads] [-b buffers]" << endl;
      exit(1);
    }
  }

  // Validate counts before allocating the pool or opening a listening socket.
  if (THREAD_POOL_SIZE <= 0 || BUFFER_SIZE <= 0) {
    cerr << "Thread and buffer counts must be positive." << endl;
    return 1;
  }

  set_log_file(LOGFILE);

  sync_print("init", "");
  MyServerSocket *server = new MyServerSocket(PORT);
  MySocket *client;

  // The order that you push services dictates the search order
  // for path prefix matching
  services.push_back(new FileService(BASEDIR));

  /*
  // the original code
  while(true) {
    sync_print("waiting_to_accept", "");
    client = server->accept();
    sync_print("client_accepted", "");
    handle_request(client);
  }
  */

  // Create the fixed pool once, after shared services and logging are initialized.
  threads.resize(THREAD_POOL_SIZE);

  for (int i = 0; i < THREAD_POOL_SIZE; i++) {
    dthread_create(&threads[i], nullptr, worker, nullptr);
  }

  while (true) {

    // Accept before waiting for queue space, as required; never hold the queue lock here.
    sync_print("waiting_to_accept", "");
    client = server->accept();
    sync_print("client_accepted", "");

    dthread_mutex_lock(&requestQueueLock);

    // Waiting releases the mutex so workers can dequeue; recheck on every wakeup.
    while (requestQueue.size() >= BUFFER_SIZE) {
      dthread_cond_wait(&not_full_cv, &requestQueueLock);
    }
    requestQueue.push_back(client);

    dthread_mutex_unlock(&requestQueueLock);

    dthread_cond_signal(&not_empty_cv);
  }

}
