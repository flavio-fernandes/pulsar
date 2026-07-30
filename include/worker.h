/*
 * worker.h
 *
 *  Created on: Apr 5, 2012
 *      Author: abhinavsingh
 */

#ifndef WORKER_H_
#define WORKER_H_

#include <pthread.h>
#include <event2/util.h>
#include "common.h"

struct _worker {
	pthread_t t;
	int started;
	int stop_requested;
	evutil_socket_t stop_sockets[2];

	struct event_base *base;
	struct event *stop_event;
	struct evhttp *http;

	server *s;
};

worker *
worker_new(server *s);

void
worker_start(worker *w);

void
worker_stop(worker *w);

void
worker_free(worker *w);

#endif /* WORKER_H_ */
