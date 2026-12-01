#include "number_entry.h"

#include <gui/modules/number_input.h>
#include <gui/view_dispatcher.h>

typedef struct {
    ViewDispatcher* dispatcher;
    int32_t value;
    bool accepted;
} NumberEntry;

static void number_entry_accept(void* context, int32_t value) {
    NumberEntry* entry = context;
    entry->value = value;
    entry->accepted = true;
    view_dispatcher_stop(entry->dispatcher);
}

static bool number_entry_back(void* context) {
    UNUSED(context);
    return false;
}

bool ruler_number_entry(
    Gui* gui, ViewPort* current, const char* heading, int32_t* value,
    int32_t minimum, int32_t maximum) {
    NumberEntry entry = {.dispatcher = view_dispatcher_alloc()};
    NumberInput* input = number_input_alloc();
    View* view = number_input_get_view(input);
    number_input_set_header_text(input, heading);
    number_input_set_result_callback(input, number_entry_accept, &entry, *value, minimum, maximum);
    view_dispatcher_set_navigation_event_callback(entry.dispatcher, number_entry_back);
    view_dispatcher_add_view(entry.dispatcher, 0, view);
    view_port_enabled_set(current, false);
    view_dispatcher_attach_to_gui(entry.dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(entry.dispatcher, 0);
    view_dispatcher_run(entry.dispatcher);
    view_dispatcher_remove_view(entry.dispatcher, 0);
    view_dispatcher_free(entry.dispatcher);
    number_input_free(input);
    view_port_enabled_set(current, true);
    if(entry.accepted) *value = entry.value;
    return entry.accepted;
}
