/* SPDX-License-Identifier: LGPL-3.0-or-later
   Copyright 2026 Marcos Magueta <maguetamarcos@gmail.com> */

#include "internal.h"
#include "plugged.h"

/* The subsystem */

static bool is(const char *text, const char *expected) {
  return text && strcmp(text, expected) == 0;
}

static const rnt_handle *reply_handle(const rnt_reply *reply) {
  if (reply->count == 1 && reply->items[0].type == RNT_ITEM_HANDLE)
    return reply->items[0].as.handle;
  return NULL;
}

static void call_operations(const rnt_handle *within) {
  const rnt_field field = {"n", {RNT_VALUE_STRING, {.string = "v"}}};
  const rnt_tuple tuple = {"r", &field, 1};
  const rnt_attribute attribute = {"n", "string"};
  const rnt_item name = {RNT_ITEM_STRING, {.string = "a"}};
  const rnt_item nothing = {.type = RNT_ITEM_NOTHING};
  const rnt_item wanted = {RNT_ITEM_TUPLE, {.tuple = tuple}};
  const rnt_item limit = {RNT_ITEM_INTEGER, {.integer = 10}};
  const rnt_item input = {RNT_ITEM_HANDLE, {.handle = within}};
  const rnt_item invocation[] = {{RNT_ITEM_LIST, {.list = {&input, 1}}}, input};
  rnt_handle *found = NULL, *missing = NULL;
  rnt_reply reply = {0}, cursor = {0}, successor = {0}, relation = {0};

  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_LIST,
                             NULL, 0, &reply) == RNT_STATUS_OK);
  CHECK(reply.count == 1 && reply.items[0].as.list.count == 2);
  if (reply.count == 1 && reply.items[0].as.list.count == 2) {
    CHECK(is(reply.items[0].as.list.items[0].as.string, "a"));
    CHECK(is(reply.items[0].as.list.items[1].as.string, "b"));
  }
  CHECK(find(within, "a", &found) == RNT_STATUS_OK && found);
  CHECK(find(within, "missing", &missing) == RNT_STATUS_NOT_FOUND && !missing);

  const rnt_item update[] = {name, {RNT_ITEM_HANDLE, {.handle = found}},
                              {RNT_ITEM_RELATION,
                               {.relation = {&attribute, 1, &tuple, 1}}}};
  const rnt_item unbind[] = {name, nothing};
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_REGISTRY, RNT_METHOD_UPDATE,
                             update, 3, &reply) == RNT_STATUS_OK);
  CHECK(reply.count == 1 && reply.items[0].as.truth);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_ASSOCIATIVE, RNT_METHOD_UPDATE,
                             unbind, 2, &successor) == RNT_STATUS_OK);
  CHECK(reply_handle(&successor) != NULL);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_ENUMERABLE, RNT_METHOD_ENUMERATE,
                             NULL, 0, &cursor) == RNT_STATUS_OK);
  CHECK(reply_handle(&cursor) != NULL);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_RELATION, RNT_METHOD_CONTAINS,
                             &wanted, 1, &reply) == RNT_STATUS_OK);
  CHECK(reply.count == 1 && reply.items[0].as.truth);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_SCHEMATICS, RNT_METHOD_DESCRIBE,
                             NULL, 0, &reply) == RNT_STATUS_OK);
  CHECK(reply.count == 1 && reply.items[0].as.list.count == 2);
  if (reply.count == 1 && reply.items[0].as.list.count == 2) {
    const rnt_item *description = reply.items[0].as.list.items;
    CHECK(is(description[0].as.string, "relation"));
    CHECK(description[1].as.list.count == 1);
    if (description[1].as.list.count == 1) {
      const rnt_item *attribute = description[1].as.list.items[0].as.list.items;
      CHECK(is(attribute[0].as.attribute.name, "n") &&
            is(attribute[0].as.attribute.domain, "string"));
    }
  }
  CHECK(rnt_execute_protocol(reply_handle(&cursor), RNT_PROTOCOL_CURSOR,
                             RNT_METHOD_FETCH, &limit, 1, &reply) == RNT_STATUS_OK);
  CHECK(reply.count == 2 && reply.items[0].as.truth &&
        reply.items[1].as.list.count == 1);
  if (reply.count == 2 && reply.items[1].as.list.count == 1) {
    const rnt_tuple fetched = reply.items[1].as.list.items[0].as.tuple;
    CHECK(fetched.degree == 1 && is(fetched.fields[0].name, "n") &&
          is(fetched.fields[0].value.as.string, "v"));
  }
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_EXECUTABLE, RNT_METHOD_INVOKE,
                             invocation, 2, &relation) == RNT_STATUS_OK);
  CHECK(reply_handle(&relation) != NULL);
  CHECK(rnt_execute_protocol(within, 99, RNT_METHOD_LIST, NULL, 0, NULL) ==
        RNT_STATUS_UNSUPPORTED);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_LIST,
                             &nothing, 1, &reply) == RNT_STATUS_INVALID);
  CHECK(reply.items == NULL && reply.count == 0 && reply.storage == NULL);
  rnt_release(found);
  rnt_release(missing);
  rnt_reply_free(&successor);
  rnt_reply_free(&cursor);
  rnt_reply_free(&relation);
  rnt_reply_free(&reply);
}

static enum rnt_status evaluate(const rnt_program *program,
                                const rnt_handle *within, rnt_answer *answer,
                                void *data) {
  (void)data;
  if (strcmp(program->source, "operations") == 0) {
    rnt_field field = {"failures", {RNT_VALUE_INTEGER, {.integer = 0}}};
    rnt_tuple tuple = {"result", &field, 1};
    rnt_item result = {RNT_ITEM_MULTIGROUP, {.multigroup = {&tuple, 1}}};

    call_operations(within);
    field.value.as.integer = check_failures;
    return rnt_answer_with(answer, &result);
  }
  if (strcmp(program->source, "nest") == 0) {
    const rnt_item args[] = {{.type = RNT_ITEM_LIST},
                             {RNT_ITEM_HANDLE, {.handle = within}}};
    return rnt_execute_protocol(within, RNT_PROTOCOL_EXECUTABLE,
                                RNT_METHOD_INVOKE, args, 2, NULL);
  }
  return RNT_STATUS_UNSUPPORTED;
}

/* The kernel */

static rnt_message asked_for(rnt_link *link, int protocol, int method) {
  rnt_message message = next(link, RNT_MESSAGE_REQUEST);
  CHECK(message.known && message.session == 2);
  CHECK(message.protocol == protocol && message.method == method);
  return message;
}

static rnt_message reply_to(const rnt_message *request,
                            const rnt_item *items, size_t count) {
  return (rnt_message){.kind = RNT_MESSAGE_REPLY, .id = request->id,
                       .protocol = request->protocol, .method = request->method,
                       .items = items, .count = count};
}

static void replied(rnt_link *link, rnt_message *request,
                    const rnt_item *results, size_t count) {
  rnt_message reply = reply_to(request, results, count);
  sent(link, &reply);
  rnt_kernel_message_free(request);
}

static void replied_handle(rnt_link *link, rnt_message *request,
                           uint64_t handle) {
  rnt_item result = {RNT_ITEM_HANDLE_ID, {.handle_id = handle}};
  replied(link, request, &result, 1);
}

static void refused(rnt_link *link, uint64_t id, const char *name) {
  const rnt_item items[] = {{RNT_ITEM_STRING, {.string = name}},
                            {RNT_ITEM_STRING, {.string = "request refused"}},
                            {.type = RNT_ITEM_LIST}};
  sent(link, &(rnt_message){.kind = RNT_MESSAGE_ERROR, .id = id,
                             .items = items, .count = 3});
}

static void operations_round_trip(void) {
  rnt_item names[] = {{RNT_ITEM_STRING, {.string = "a"}},
                      {RNT_ITEM_STRING, {.string = "b"}}};
  rnt_item attribute[] = {{RNT_ITEM_ATTRIBUTE, {.attribute = {"n", "string"}}},
                          {.type = RNT_ITEM_LIST}};
  rnt_item attributes = {RNT_ITEM_LIST, {.list = {attribute, 2}}};
  rnt_item description[] = {{RNT_ITEM_STRING, {.string = "relation"}},
                             {RNT_ITEM_LIST, {.list = {&attributes, 1}}}};
  rnt_field field = {"n", {RNT_VALUE_STRING, {.string = "v"}}};
  rnt_item tuples[] = {{RNT_ITEM_TUPLE, {.tuple = {"r", &field, 1}}}};
  rnt_item truth = {RNT_ITEM_BOOL, {.truth = true}};
  rnt_item listed = {RNT_ITEM_LIST, {.list = {names, 2}}};
  rnt_item described = {RNT_ITEM_LIST, {.list = {description, 2}}};
  rnt_item fetched[] = {truth, {RNT_ITEM_LIST, {.list = {tuples, 1}}}};
  rnt_link *link = plugged();
  rnt_message message;

  if (!link)
    return;
  ask_evaluate(link, 2, 2, "operations", 200);
  message = asked_for(link, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_LIST);
  CHECK(message.handle == 200 && message.count == 0);
  rnt_message bad_reply = reply_to(&message, &truth, 1);
  CHECK(rnt_kernel_send(link, &bad_reply) == RNT_STATUS_INVALID);
  replied(link, &message, &listed, 1);

  message = asked_for(link, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_FIND);
  CHECK(says(&message, 0, "a"));
  replied_handle(link, &message, 201);

  message = asked_for(link, RNT_PROTOCOL_DIRECTORY, RNT_METHOD_FIND);
  CHECK(says(&message, 0, "missing"));
  refused(link, message.id, "not-found");
  rnt_kernel_message_free(&message);

  message = asked_for(link, RNT_PROTOCOL_REGISTRY, RNT_METHOD_UPDATE);
  CHECK(says(&message, 0, "a"));
  CHECK(item(&message, 1, RNT_ITEM_HANDLE_ID)->as.handle_id == 201);
  if (item(&message, 2, RNT_ITEM_RELATION)->type) {
    const rnt_relation *relation = &message.items[2].as.relation;
    CHECK(relation->degree == 1 && is(relation->heading[0].domain, "string"));
    CHECK(relation->cardinality == 1 && is(relation->tuples[0].type, "r"));
  }
  replied(link, &message, &truth, 1);

  message = asked_for(link, RNT_PROTOCOL_ASSOCIATIVE, RNT_METHOD_UPDATE);
  CHECK(says(&message, 0, "a") && item(&message, 1, RNT_ITEM_NOTHING)->type);
  replied_handle(link, &message, 202);

  message = asked_for(link, RNT_PROTOCOL_ENUMERABLE, RNT_METHOD_ENUMERATE);
  replied_handle(link, &message, 203);

  message = asked_for(link, RNT_PROTOCOL_RELATION, RNT_METHOD_CONTAINS);
  if (item(&message, 0, RNT_ITEM_TUPLE)->type) {
    const rnt_tuple *tuple = &message.items[0].as.tuple;
    CHECK(is(tuple->type, "r") && tuple->degree == 1);
    CHECK(is(tuple->fields[0].value.as.string, "v"));
  }
  replied(link, &message, &truth, 1);

  message = asked_for(link, RNT_PROTOCOL_SCHEMATICS, RNT_METHOD_DESCRIBE);
  replied(link, &message, &described, 1);

  message = asked_for(link, RNT_PROTOCOL_CURSOR, RNT_METHOD_FETCH);
  CHECK(message.handle == 203);
  CHECK(item(&message, 0, RNT_ITEM_INTEGER)->as.integer == 10);
  replied(link, &message, fetched, 2);

  message = asked_for(link, RNT_PROTOCOL_EXECUTABLE, RNT_METHOD_INVOKE);
  const rnt_item *inputs = item(&message, 0, RNT_ITEM_LIST);
  CHECK(inputs->as.list.count == 1);
  if (inputs->as.list.count == 1)
    CHECK(inputs->as.list.items[0].as.handle_id == 200);
  CHECK(item(&message, 1, RNT_ITEM_HANDLE_ID)->as.handle_id == 200);
  replied_handle(link, &message, 204);

  for (uint64_t dropped = 201; dropped <= 204; dropped++) {
    message = next(link, RNT_MESSAGE_DROP);
    CHECK(message.session == 2 && message.handle == dropped);
    rnt_kernel_message_free(&message);
  }
  message = next(link, RNT_MESSAGE_REPLY);
  CHECK(message.id == 2);
  rnt_multigroup result = item(&message, 0, RNT_ITEM_MULTIGROUP)->as.multigroup;
  CHECK(result.cardinality == 1);
  if (result.cardinality == 1) {
    CHECK(result.tuples[0].degree == 1 &&
          result.tuples[0].fields[0].value.type == RNT_VALUE_INTEGER &&
          result.tuples[0].fields[0].value.as.integer == 0);
  }
  rnt_kernel_message_free(&message);
  unplugged(link);
}

/* Each evaluation asks for another, until the subsystem refuses one
   past its depth, and then every one is refused on the way back. */
static void nesting_is_bounded(void) {
  uint64_t requests[RNT_DEPTH_MAX], asks = 2;
  size_t depth = 0;
  rnt_link *link = plugged();
  rnt_message message;

  if (!link)
    return;
  ask_evaluate(link, asks, 2, "nest", 200);
  while (depth < RNT_DEPTH_MAX) {
    message = asked_for(link, RNT_PROTOCOL_EXECUTABLE, RNT_METHOD_INVOKE);
    requests[depth++] = message.id;
    rnt_kernel_message_free(&message);
    ask_evaluate(link, ++asks, 2, "nest", 200);
  }
  while (depth) {
    message = next(link, RNT_MESSAGE_ERROR);
    CHECK(message.id == asks && says(&message, 0, "refused"));
    asks--;
    rnt_kernel_message_free(&message);
    refused(link, requests[--depth], "refused");
  }
  message = next(link, RNT_MESSAGE_ERROR);
  CHECK(message.id == 2 && says(&message, 0, "refused"));
  rnt_kernel_message_free(&message);
  unplugged(link);
}

/* An answer to nothing the subsystem asked leaves it disconnected. */
static void out_of_turn_disconnects(void) {
  rnt_link *link = plugged();
  rnt_message message;
  int code = -1;
  bool signaled = true;

  if (!link)
    return;
  found(link, 999, 1);
  CHECK(rnt_kernel_receive(link, &message) == RNT_STATUS_DISCONNECTED);
  CHECK(rnt_kernel_exited(link, true, &code, &signaled));
  CHECK(!signaled && code == 1);
  rnt_kernel_close(link);
}

int main(int count, char **arguments) {
  if (count > 1 && strcmp(arguments[1], "subsystem") == 0)
    return subsystem(evaluate);
  self = arguments[0];
  RUN(operations_round_trip);
  RUN(nesting_is_bounded);
  RUN(out_of_turn_disconnects);
  return RESULT;
}
