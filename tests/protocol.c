/* SPDX-License-Identifier: LGPL-3.0-or-later
   Copyright 2026 Marcos Magueta <maguetamarcos@gmail.com> */

#include "internal.h"
#include "plugged.h"

/* The subsystem */

static bool is(const char *text, const char *expected) {
  return text && strcmp(text, expected) == 0;
}

static const rnt_handle *reply_handle(const rnt_reply *reply) {
  const rnt_item *handle = item_at(reply->items, reply->count, 0, RNT_ITEM_HANDLE);
  return reply->count == 1 && handle ? handle->as.handle : NULL;
}

static const rnt_item *list_with_count(const rnt_item *list, size_t count) {
  return list && list->type == RNT_ITEM_LIST && list->as.list.count == count
             ? list->as.list.items
             : NULL;
}

static bool sample_tuple(const rnt_tuple *tuple) {
  return is(tuple->type, "r") && tuple->degree == 1 && tuple->fields &&
         is(tuple->fields[0].name, "n") &&
         tuple->fields[0].value.type == RNT_VALUE_STRING &&
         is(tuple->fields[0].value.as.string, "v");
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
  const rnt_item *names = reply.count == 1 ? list_with_count(reply.items, 2) : NULL;
  CHECK(names && names[0].type == RNT_ITEM_STRING && is(names[0].as.string, "a") &&
        names[1].type == RNT_ITEM_STRING && is(names[1].as.string, "b"));
  CHECK(find(within, "a", &found) == RNT_STATUS_OK && found);
  CHECK(find(within, "missing", &missing) == RNT_STATUS_NOT_FOUND && !missing);

  const rnt_item update[] = {name, {RNT_ITEM_HANDLE, {.handle = found}},
                              {RNT_ITEM_RELATION,
                               {.relation = {&attribute, 1, &tuple, 1}}}};
  const rnt_item unbind[] = {name, nothing};
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_REGISTRY, RNT_METHOD_UPDATE,
                             update, 3, &reply) == RNT_STATUS_OK);
  const rnt_item *updated = item_at(reply.items, reply.count, 0, RNT_ITEM_BOOL);
  CHECK(reply.count == 1 && updated && updated->as.truth);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_ASSOCIATIVE, RNT_METHOD_UPDATE,
                             unbind, 2, &successor) == RNT_STATUS_OK);
  CHECK(reply_handle(&successor) != NULL);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_ENUMERABLE, RNT_METHOD_ENUMERATE,
                             NULL, 0, &cursor) == RNT_STATUS_OK);
  CHECK(reply_handle(&cursor) != NULL);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_RELATION, RNT_METHOD_CONTAINS,
                             &wanted, 1, &reply) == RNT_STATUS_OK);
  const rnt_item *contains = item_at(reply.items, reply.count, 0, RNT_ITEM_BOOL);
  CHECK(reply.count == 1 && contains && contains->as.truth);
  CHECK(rnt_execute_protocol(within, RNT_PROTOCOL_SCHEMATICS, RNT_METHOD_DESCRIBE,
                             NULL, 0, &reply) == RNT_STATUS_OK);
  const rnt_item *description =
      reply.count == 1 ? list_with_count(reply.items, 2) : NULL;
  CHECK(description && description[0].type == RNT_ITEM_STRING &&
        is(description[0].as.string, "relation"));
  const rnt_item *attributes =
      description ? list_with_count(&description[1], 1) : NULL;
  const rnt_item *parts = list_with_count(attributes, 2);
  CHECK(parts && parts[0].type == RNT_ITEM_ATTRIBUTE &&
        is(parts[0].as.attribute.name, "n") &&
        is(parts[0].as.attribute.domain, "string"));
  CHECK(rnt_execute_protocol(reply_handle(&cursor), RNT_PROTOCOL_CURSOR,
                             RNT_METHOD_FETCH, &limit, 1, &reply) == RNT_STATUS_OK);
  const rnt_item *exhausted = item_at(reply.items, reply.count, 0, RNT_ITEM_BOOL);
  const rnt_item *fetched =
      reply.count == 2 && reply.items ? list_with_count(&reply.items[1], 1) : NULL;
  CHECK(reply.count == 2 && exhausted && exhausted->as.truth);
  CHECK(fetched && fetched->type == RNT_ITEM_TUPLE &&
        sample_tuple(&fetched->as.tuple));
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
  CHECK(has_handle_id(&message, 1, 201));
  const rnt_item *binding = item(&message, 2, RNT_ITEM_RELATION);
  CHECK(binding != NULL);
  if (binding) {
    const rnt_relation *relation = &binding->as.relation;
    CHECK(relation->degree == 1 && relation->heading &&
          is(relation->heading[0].domain, "string"));
    CHECK(relation->cardinality == 1 && relation->tuples &&
          sample_tuple(&relation->tuples[0]));
  }
  replied(link, &message, &truth, 1);

  message = asked_for(link, RNT_PROTOCOL_ASSOCIATIVE, RNT_METHOD_UPDATE);
  CHECK(says(&message, 0, "a") && item(&message, 1, RNT_ITEM_NOTHING));
  replied_handle(link, &message, 202);

  message = asked_for(link, RNT_PROTOCOL_ENUMERABLE, RNT_METHOD_ENUMERATE);
  replied_handle(link, &message, 203);

  message = asked_for(link, RNT_PROTOCOL_RELATION, RNT_METHOD_CONTAINS);
  const rnt_item *wanted = item(&message, 0, RNT_ITEM_TUPLE);
  CHECK(wanted && sample_tuple(&wanted->as.tuple));
  replied(link, &message, &truth, 1);

  message = asked_for(link, RNT_PROTOCOL_SCHEMATICS, RNT_METHOD_DESCRIBE);
  replied(link, &message, &described, 1);

  message = asked_for(link, RNT_PROTOCOL_CURSOR, RNT_METHOD_FETCH);
  CHECK(message.handle == 203);
  const rnt_item *limit = item(&message, 0, RNT_ITEM_INTEGER);
  CHECK(limit && limit->as.integer == 10);
  replied(link, &message, fetched, 2);

  message = asked_for(link, RNT_PROTOCOL_EXECUTABLE, RNT_METHOD_INVOKE);
  const rnt_item *inputs = list_with_count(item(&message, 0, RNT_ITEM_LIST), 1);
  CHECK(inputs && inputs[0].type == RNT_ITEM_HANDLE_ID &&
        inputs[0].as.handle_id == 200);
  CHECK(has_handle_id(&message, 1, 200));
  replied_handle(link, &message, 204);

  for (uint64_t dropped = 201; dropped <= 204; dropped++) {
    message = next(link, RNT_MESSAGE_DROP);
    CHECK(message.session == 2 && message.handle == dropped);
    rnt_kernel_message_free(&message);
  }
  message = next(link, RNT_MESSAGE_REPLY);
  CHECK(message.id == 2);
  const rnt_item *result = item(&message, 0, RNT_ITEM_MULTIGROUP);
  CHECK(result && result->as.multigroup.cardinality == 1 &&
        result->as.multigroup.tuples);
  if (result && result->as.multigroup.cardinality == 1 &&
      result->as.multigroup.tuples) {
    const rnt_tuple *tuple = result->as.multigroup.tuples;
    CHECK(tuple->degree == 1 && tuple->fields &&
          tuple->fields[0].value.type == RNT_VALUE_INTEGER &&
          tuple->fields[0].value.as.integer == 0);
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
  int code = -1;
  bool signaled = true;

  if (!link)
    return;
  found(link, 999, 1);
  expect_disconnect(link);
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
