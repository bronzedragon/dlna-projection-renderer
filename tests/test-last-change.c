/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Exercise the real collector and XML builder without a UPnP network device. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "upnp_device.h"
#include "upnp_service.h"
#include "variable-container.h"

static int notifications;
int upnp_device_notify(struct upnp_device *device, const char *serviceID,
                       const char **names, const char **values, int count) {
    (void)device;
    assert(strcmp(serviceID, "test-service") == 0);
    assert(count == 1 && strcmp(names[0], "LastChange") == 0);
    assert(values[0] != NULL);
    ++notifications;
    return 0;
}

int main(void) {
    enum { COUNT = 70, LAST_CHANGE = 69 };
    struct var_meta vars[COUNT] = {0};
    char names[COUNT][24];
    for (int i = 0; i < COUNT; ++i) {
        snprintf(names[i], sizeof(names[i]), "TestVar%d", i);
        vars[i].id = i;
        vars[i].name = i == LAST_CHANGE ? "LastChange" : names[i];
        vars[i].default_value = "0";
        vars[i].datatype = DATATYPE_STRING;
    }
    variable_container_t *v = VariableContainer_new(COUNT, vars);
    upnp_last_change_collector_t *c = UPnPLastChangeCollector_new(
        v, "urn:schemas-upnp-org:metadata-1-0/AVT/", NULL, "test-service");
    assert(c && notifications == 1);
    const char *xml = VariableContainer_get(v, LAST_CHANGE, NULL);
    assert(strstr(xml, "TestVar32") && strstr(xml, "TestVar68"));
    assert(!strstr(xml, "<LastChange"));
    UPnPLastChangeCollector_add_ignore(c, 31);
    UPnPLastChangeCollector_add_ignore(c, 32);
    UPnPLastChangeCollector_add_ignore(c, 64);
    UPnPLastChangeCollector_add_ignore(c, 68);
    assert(VariableContainer_change(v, 31, "1"));
    assert(VariableContainer_change(v, 32, "1"));
    assert(VariableContainer_change(v, 64, "1"));
    assert(VariableContainer_change(v, 68, "1"));
    assert(notifications == 1);
    /* Low IDs must not alias ignored high IDs. */
    assert(VariableContainer_change(v, 0, "1"));
    assert(notifications == 2);
    assert(VariableContainer_change(v, 33, "1"));
    assert(notifications == 3);
    assert(strstr(VariableContainer_get(v, LAST_CHANGE, NULL), "TestVar33"));
    UPnPLastChangeCollector_start(c);
    assert(VariableContainer_change(v, 63, "1"));
    assert(VariableContainer_change(v, 65, "1"));
    assert(notifications == 3);
    UPnPLastChangeCollector_finish(c);
    assert(notifications == 4);
    xml = VariableContainer_get(v, LAST_CHANGE, NULL);
    assert(strstr(xml, "TestVar63") && strstr(xml, "TestVar65"));
    assert(!strstr(xml, "TestVar64"));
    assert(!VariableContainer_change(v, 65, "1"));
    assert(notifications == 4);
    puts("PASS: LastChange collector capacity, ignore isolation and batching");
    UPnPLastChangeCollector_delete(c);
    assert(VariableContainer_change(v, 0, "2"));
    assert(notifications == 4);
    VariableContainer_delete(v);
    puts("PASS: LastChange collector detach and container cleanup");
    return 0;
}
