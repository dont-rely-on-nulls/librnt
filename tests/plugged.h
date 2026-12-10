/* SPDX-License-Identifier: LGPL-3.0-or-later
   Copyright 2026 Marcos Magueta <maguetamarcos@gmail.com> */

/* plugged.h: for a test program that plays both ends. Run plainly it is
   the kernel, and it spawns itself with "subsystem" as the subsystem,
   which offers lang, starts as test, finds y under its root, and
   serves until stopped. */

#ifndef PLUGGED_H
#define PLUGGED_H

#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "rnt.h"
#include "rnt_kernel.h"

static const char *self;

static enum rnt_status find(const rnt_handle *under, const char *name,
                            rnt_handle **found) {
  const rnt_item argument = {RNT_ITEM_STRING, {.string = name}};
  rnt_reply reply = {0};
  enum rnt_status status = rnt_execute_protocol(
      under, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_FIND, &argument, 1, &reply);

  *found = NULL;
  if (status == RNT_STATUS_OK) {
    if (reply.count != 1 || !reply.items)
      status = RNT_STATUS_INVALID;
    else if (reply.items[0].type == RNT_ITEM_NOTHING)
      status = RNT_STATUS_NOT_FOUND;
    else if (reply.items[0].type == RNT_ITEM_HANDLE && reply.items[0].as.handle) {
      /* The find result must outlive the reply. */
      *found = rnt_retain(reply.items[0].as.handle);
      if (!*found)
        status = RNT_STATUS_NO_MEMORY;
    } else
      status = RNT_STATUS_INVALID;
  }
  rnt_reply_free(&reply);
  return status;
}

static int subsystem(rnt_evaluate_body evaluate) {
  rnt_handle *root = NULL, *found = NULL;

  if (rnt_offer("lang", evaluate, NULL) != RNT_STATUS_OK ||
      rnt_start("test", NULL, NULL, &root) != RNT_STATUS_OK)
    return 1;
  enum rnt_status status = find(root, "y", &found);
  if (status == RNT_STATUS_OK)
    status = rnt_serve();
  else
    rnt_stop();
  rnt_release(found);
  rnt_release(root);
  return status != RNT_STATUS_OK || RESULT;
}

static enum rnt_status receive(rnt_link *link, rnt_message *message) {
  if (!rnt_kernel_ready(link, 10000)) {
    fprintf(stderr, "timed out waiting for a subsystem message\n");
    rnt_kernel_close(link);
    exit(EXIT_FAILURE);
  }
  return rnt_kernel_receive(link, message);
}

static rnt_message next(rnt_link *link, enum rnt_message_kind kind) {
  rnt_message message = {0};
  enum rnt_status status = receive(link, &message);
  if (status != RNT_STATUS_OK || message.kind != kind) {
    fprintf(stderr, "expected message kind %d, got %d (status %d)\n",
            (int)kind, (int)message.kind, (int)status);
    rnt_kernel_message_free(&message);
    rnt_kernel_close(link);
    exit(EXIT_FAILURE);
  }
  return message;
}

static void expect_disconnect(rnt_link *link) {
  rnt_message message = {0};
  enum rnt_status status = receive(link, &message);
  if (status != RNT_STATUS_DISCONNECTED || message.memory) {
    fprintf(stderr, "expected disconnection, got status %d and message kind %d\n",
            (int)status, (int)message.kind);
    rnt_kernel_message_free(&message);
    rnt_kernel_close(link);
    exit(EXIT_FAILURE);
  }
}

static const rnt_item *item_at(const rnt_item *items, size_t count, size_t i,
                              enum rnt_item_type type) {
  return items && i < count && items[i].type == type ? &items[i] : NULL;
}

static const rnt_item *item(const rnt_message *message, size_t i,
                            enum rnt_item_type type) {
  return item_at(message->items, message->count, i, type);
}

static bool says(const rnt_message *message, size_t i, const char *text) {
  const rnt_item *string = item(message, i, RNT_ITEM_STRING);
  return string && string->as.string && strcmp(string->as.string, text) == 0;
}

static bool has_handle_id(const rnt_message *message, size_t i, uint64_t id) {
  const rnt_item *handle = item(message, i, RNT_ITEM_HANDLE_ID);
  return handle && handle->as.handle_id == id;
}

static void sent(rnt_link *link, const rnt_message *message) {
  enum rnt_status status = rnt_kernel_send(link, message);
  if (status != RNT_STATUS_OK) {
    fprintf(stderr, "could not send message kind %d (status %d)\n",
            (int)message->kind, (int)status);
    rnt_kernel_close(link);
    exit(EXIT_FAILURE);
  }
}

static void ask_evaluate(rnt_link *link, uint64_t id, uint64_t session,
                         const char *source, uint64_t within) {
  const rnt_item items[] = {{RNT_ITEM_STRING, {.string = "lang"}},
                            {RNT_ITEM_STRING, {.string = source}},
                            {RNT_ITEM_HANDLE_ID, {.handle_id = within}},
                            {.type = RNT_ITEM_LIST}};
  sent(link, &(rnt_message){.kind = RNT_MESSAGE_EVALUATE, .id = id,
                             .session = session, .items = items, .count = 4});
}

static void found(rnt_link *link, uint64_t id, uint64_t handle) {
  const rnt_item result = {RNT_ITEM_HANDLE_ID, {.handle_id = handle}};
  sent(link, &(rnt_message){.kind = RNT_MESSAGE_REPLY, .id = id,
                             .protocol = RNT_PROTOCOL_DIRECTORY,
                             .method = RNT_METHOD_FIND,
                             .items = &result, .count = 1});
}

/* Plugs the subsystem into session 1 with root 100. Its find of y is
   answered, unless left to the caller in [find]. */
static rnt_link *plugged_leaving(uint64_t *find) {
  const char *arguments[] = {self, "subsystem", NULL};
  rnt_link *link = rnt_kernel_spawn(self, arguments);
  rnt_message message;
  uint64_t hello;

  CHECK(link != NULL);
  if (!link)
    return NULL;
  message = next(link, RNT_MESSAGE_HELLO);
  CHECK(says(&message, 0, "test"));
  hello = message.id;
  rnt_kernel_message_free(&message);
  sent(link, &(rnt_message){.kind = RNT_MESSAGE_OFFERS, .id = 1});
  message = next(link, RNT_MESSAGE_REPLY);
  CHECK(message.id == 1);
  const rnt_item *languages = item(&message, 0, RNT_ITEM_LIST);
  CHECK(languages && languages->as.list.count == 1);
  if (languages && languages->as.list.count == 1) {
    const rnt_item *language =
        item_at(languages->as.list.items, languages->as.list.count, 0,
                RNT_ITEM_STRING);
    CHECK(language && language->as.string &&
          strcmp(language->as.string, "lang") == 0);
  }
  rnt_kernel_message_free(&message);
  sent(link, &(rnt_message){.kind = RNT_MESSAGE_WELCOME, .id = hello,
                             .session = 1, .handle = 100});
  message = next(link, RNT_MESSAGE_REQUEST);
  CHECK(message.session == 1 && message.handle == 100);
  CHECK(message.known && says(&message, 0, "y"));
  CHECK(message.protocol == RNT_PROTOCOL_DIRECTORY &&
        message.method == RNT_METHOD_FIND);
  if (find)
    *find = message.id;
  else
    found(link, message.id, 101);
  rnt_kernel_message_free(&message);
  return link;
}

static rnt_link *plugged(void) { return plugged_leaving(NULL); }

/* Stops the subsystem, which says bye and exits cleanly. */
static void unplugged(rnt_link *link) {
  rnt_message message;
  int code = -1;
  bool signaled = true;

  sent(link, &(rnt_message){.kind = RNT_MESSAGE_STOP});
  message = next(link, RNT_MESSAGE_BYE);
  rnt_kernel_message_free(&message);
  CHECK(rnt_kernel_exited(link, true, &code, &signaled));
  CHECK(!signaled && code == 0);
  rnt_kernel_close(link);
}

#endif
