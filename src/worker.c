/*
 * worker.c
 *
 *  Created on: Apr 5, 2012
 *      Author: abhinavsingh
 */

#include <stdlib.h>
#include <assert.h>
#include <errno.h>

#include <sys/socket.h>

#include <event2/event.h>
#include <event2/http.h>
#include <event2/buffer.h>
#include <event2/keyvalq_struct.h>
#include <event2/util.h>

#include "server.h"
#include "worker.h"

void
worker_handler(struct evhttp_request *req, void *arg) {
	//worker *w = arg;
	int ret;

	struct evhttp_connection *conn;
	enum evhttp_cmd_type method;
	const struct evhttp_uri *uri;
	struct evkeyvalq *headers;

	const char *host, *uri_host, *uri_path, *uri_query, *uri_user_info, *uri_scheme;
	ev_uint16_t port;
	char *addr;
	int uri_port;

	struct evkeyval *header;
	struct evkeyvalq *out_headers;
	struct evbuffer *buffer;

	/* fetch request data */
	conn = evhttp_request_get_connection(req);
	host = evhttp_request_get_host(req);
	evhttp_connection_get_peer(conn, &addr, &port);
	method = evhttp_request_get_command(req);
	uri = evhttp_request_get_evhttp_uri(req);
	headers = evhttp_request_get_input_headers(req);
	uri_host = evhttp_uri_get_host(uri);
	uri_path = evhttp_uri_get_path(uri);
	uri_query = evhttp_uri_get_query(uri);
	uri_user_info = evhttp_uri_get_userinfo(uri);
	uri_scheme = evhttp_uri_get_scheme(uri);
	uri_port = evhttp_uri_get_port(uri);

	/* simple log */
	/*for(header=headers->tqh_first; header; header=header->next.tqe_next) {
		printf("%s: %s\n", header->key, header->value);
	}*/

	/*printf("addr:%s, port:%d, host:%s, method:%d, host:%s, path:%s, query:%s, user info:%s, scheme:%s, port:%d\n",
			addr, port, host, method, uri_host, uri_path, uri_query, uri_user_info, uri_scheme, uri_port);*/

	/* prepare out headers */
	out_headers = evhttp_request_get_output_headers(req);
	evhttp_add_header(out_headers, "Content-Type", "text/html; charset=UTF-8");
	evhttp_add_header(out_headers, "Server", SERVER_NAME);

	/* prepare out buffer */
	buffer = evbuffer_new();
	ret = evbuffer_add_printf(buffer, "%s", "hello world!");
	assert(ret != -1);

	/* reply */
	evhttp_send_reply(req, HTTP_OK, "OK", buffer);

	evbuffer_free(buffer);
}

void
worker_free(worker *w) {
	int i;

	if (w == NULL) return;
	if (w->started) {
		worker_stop(w);
		i = pthread_join(w->t, NULL);
		assert(i == 0);
	}

	if (w->stop_sockets[0] >= 0) evutil_closesocket(w->stop_sockets[0]);
	if (w->stop_sockets[1] >= 0) evutil_closesocket(w->stop_sockets[1]);
	if (w->http != NULL) evhttp_free(w->http);
	if (w->stop_event != NULL) event_free(w->stop_event);
	if (w->base != NULL) event_base_free(w->base);
	free(w);
}

static void
worker_stop_handler(evutil_socket_t fd, short event, void *arg) {
	char drain[32];
	worker *w = arg;

	(void)event;
	while (recv(fd, drain, sizeof(drain), 0) > 0) {
	}
	event_base_loopexit(w->base, NULL);
}

static void *
worker_main(void *arg) {
	int ret;
	worker *w = arg;

	w->base = event_base_new();
	assert(w->base != NULL);

	w->http = evhttp_new(w->base);
	assert(w->http != NULL);

	w->stop_event = event_new(w->base, w->stop_sockets[0],
		EV_READ|EV_PERSIST, &worker_stop_handler, w);
	assert(w->stop_event != NULL);
	ret = event_add(w->stop_event, NULL);
	assert(ret == 0);

	ret = evhttp_accept_socket(w->http, w->s->fd);
	assert(ret == 0);

	evhttp_set_gencb(w->http, &worker_handler, w);

	ret = event_base_dispatch(w->base);
	assert(ret == 0);

	evhttp_free(w->http);
	w->http = NULL;
	event_free(w->stop_event);
	w->stop_event = NULL;
	event_base_free(w->base);
	w->base = NULL;
	evutil_closesocket(w->stop_sockets[0]);
	w->stop_sockets[0] = -1;

	return NULL;
}

worker *
worker_new(server *s) {
	worker *w;
	w = calloc(1, sizeof(worker));

	w->s = s;
	w->stop_sockets[0] = -1;
	w->stop_sockets[1] = -1;

	return w;
}

void
worker_start(worker *w) {
	int ret;

	ret = evutil_socketpair(AF_UNIX, SOCK_DGRAM, 0, w->stop_sockets);
	assert(ret == 0);
	ret = evutil_make_socket_nonblocking(w->stop_sockets[0]);
	assert(ret == 0);
	ret = evutil_make_socket_nonblocking(w->stop_sockets[1]);
	assert(ret == 0);

	ret = pthread_create(&w->t, NULL, worker_main, w);
	assert(ret == 0);
	w->started = 1;
}

void
worker_stop(worker *w) {
	char stop;
	int ret;

	if (w == NULL || !w->started || w->stop_requested) return;

	stop = 1;
	do {
		ret = send(w->stop_sockets[1], &stop, sizeof(stop), 0);
	} while (ret < 0 && errno == EINTR);

	assert(ret >= 0 || errno == EAGAIN || errno == EWOULDBLOCK);
	if (ret >= 0 || errno == EAGAIN || errno == EWOULDBLOCK) {
		w->stop_requested = 1;
	}
}
