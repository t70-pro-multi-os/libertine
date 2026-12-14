/*
 * Copyright 2017 Canonical Ltd
 *
 * Libertine is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License, version 3, as published by the
 * Free Software Foundation.
 *
 * Libertine is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
 * A PARTICULAR PURPOSE.  See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */


#include "libertined.h"

#include <gio/gio.h>
#include <json-glib/json-glib.h>

#include <thread>
#include <chrono>

namespace
{
constexpr auto SERVICE_INTERFACE            = "com.lomiri.libertine.Service";
constexpr auto OPERATIONS_INTERFACE         = "com.lomiri.libertine.Service.Operations";
constexpr auto OPERATIONS_OBJECT            = "/com/lomiri/libertine/Service/Operations";
constexpr auto OPERATIONS_MONITOR_INTERFACE = "com.lomiri.libertine.Service.OperationsMonitor";
constexpr auto OPERATIONS_MONITOR_OBJECT    = "/com/lomiri/libertine/Service/OperationsMonitor";
constexpr auto SESSION_DBUS_ENV_VAR         = "DBUS_SESSION_BUS_ADDRESS";
constexpr auto SERVICE_NAME                 = "libertined";


static GDBusConnection * sessionBus()
{
  static gchar * dbusAddress = NULL;
  static GDBusConnection * connection = NULL;
  static GMutex mutex = { };

  g_autoptr(GMutexLocker) locker = g_mutex_locker_new(&mutex);

  // check if D-Bus address has changed since static vars were initialized
  const gchar * currentDbusAddress = getenv(SESSION_DBUS_ENV_VAR);
  if (g_strcmp0(currentDbusAddress, dbusAddress) != 0 || !connection)
  {
    if (dbusAddress)
    {
      g_free(dbusAddress);
      dbusAddress = NULL;
    }
    if (connection)
    {
      g_object_unref(connection);
      connection = NULL;
    }

    g_autoptr(GError) err = NULL;
  
    dbusAddress = g_strdup(currentDbusAddress);
    if (!dbusAddress)
    {
      connection = g_bus_get_sync(
        G_BUS_TYPE_SESSION, /* cancellable */ NULL, /* error */ &err);
    } else {
      connection = g_dbus_connection_new_for_address_sync(dbusAddress,
        static_cast<GDBusConnectionFlags>(
          G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
        /* observer */ NULL, /* cancellable */ NULL, /* error */ &err);
    }

    if (!connection)
    {
      g_error("Error connecting to %s: %s",
        dbusAddress ? dbusAddress : "session bus",
        err ? err->message : "(NULL error?)");
    }
  }

  /* g_object_ref returns gpointer; newer glib headers made the implicit
     conversion an error on Focal's gcc. */
  return static_cast<GDBusConnection *>(g_object_ref(connection));
};


static GVariant *
dbusCall(GDBusConnection * bus, const gchar * iface, const gchar * path,
         const gchar * method, GVariant * args, const GVariantType* reply_type)
{
  g_autoptr(GError) err = NULL;
  auto response = g_dbus_connection_call_sync(bus, SERVICE_INTERFACE, path, iface, method,
    args, reply_type, G_DBUS_CALL_FLAGS_NONE, /* timeout_msec - default */ -1,
    /* cancellable */ NULL, &err);

  if (!response)
  {
    g_warning("error calling result: %s", err ? err->message : "(NULL err?)");
    return NULL;
  }

  return response;
}

static bool
isRunning(GDBusConnection * bus, const gchar * path)
{
  g_autoptr(GVariant) args = dbusCall(bus, OPERATIONS_MONITOR_INTERFACE, OPERATIONS_MONITOR_OBJECT,
    "running", g_variant_new("(s)", path), G_VARIANT_TYPE("(b)"));

  if (!args)
  {
    g_warning("lastError - no arguments?");
    return false;
  }

  gboolean ret = false;
  g_variant_get(args, "(b)", &ret);

  return ret;
}

static gchar*
result(GDBusConnection * bus, const gchar * path)
{
  g_autoptr(GVariant) args = dbusCall(bus, OPERATIONS_MONITOR_INTERFACE, OPERATIONS_MONITOR_OBJECT,
    "result", g_variant_new("(s)", path), G_VARIANT_TYPE("(s)"));

  if (!args)
  {
    g_warning("lastError - no arguments?");
    return NULL;
  }

  gchar * ret = NULL;
  g_variant_get(args, "(s)", &ret);

  return ret;
}

static gchar *
lastError(GDBusConnection * bus, const gchar * path)
{
  g_autoptr(GVariant) args = dbusCall(bus, OPERATIONS_MONITOR_INTERFACE, OPERATIONS_MONITOR_OBJECT,
    "last_error", g_variant_new("(s)", path), G_VARIANT_TYPE("(s)"));

  if (!args)
  {
    g_warning("lastError - no arguments?");
    return NULL;
  }

  gchar * ret = NULL;
  g_variant_get(args, "(s)", &ret);

  return ret;
}

static gchar *
call(GDBusConnection * bus, const gchar * method, GVariant * args)
{
  g_autoptr(GVariant) results = dbusCall(bus, OPERATIONS_INTERFACE, OPERATIONS_OBJECT, method,
    args, G_VARIANT_TYPE("(o)"));

  if (!results)
  {
    return NULL;
  }

  gchar * ret = NULL;
  g_variant_get(results, "(o)", &ret);

  return ret;
}

static bool
waitForFinish(GDBusConnection * bus, const gchar * path)
{
  std::chrono::microseconds wait(500);
  for (auto i = 0; i < 2000; ++i)
  {
    if (!isRunning(bus, path))
    {
      return true;
    }
    std::this_thread::sleep_for(wait);
  }
  return !isRunning(bus, path);
}

gchar*
container_info(char const* container_id, const gchar * key)
{
  g_autoptr(GDBusConnection) bus = sessionBus();

  g_autofree gchar * path = call(bus, "container_info", g_variant_new("(s)", container_id));

  if (!path)
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return g_strdup("");
  }

  if (!waitForFinish(bus, path))
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return g_strdup("");
  }

  g_autofree gchar * error = lastError(bus, path);
  if (error && strlen(error) > 0)
  {
    g_warning("error: %s", error);

    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return g_strdup("");
  }

  g_autofree gchar * json = result(bus, path);

  if (!json) {
    g_warning("error: Libertine returns empty result");
    return g_strdup("");
  }

  g_autoptr(JsonParser) parser = json_parser_new();
  g_autoptr(GError) gerr = NULL;

  json_parser_load_from_data(
      parser, json, /* length - NULL-terminated */ -1, &gerr);
  if (gerr != NULL)
  {
    g_warning("error: %s", gerr->message);
    return g_strdup("");
  }

  JsonNode *root = json_parser_get_root(parser);
  if (!JSON_NODE_HOLDS_OBJECT(root))
  {
    g_warning("error: Libertine returns incorrect JSON type");
    return g_strdup("");
  };

  JsonObject *jsonObj = json_node_get_object(root);
  /* json_object_get_string_member_with_default needs json-glib >= 1.6;
     Focal ships 1.4, so spell the NULL default out with a member check. */
  const gchar * value = json_object_has_member(jsonObj, key)
    ? json_object_get_string_member(jsonObj, key)
    : /* default_value */ NULL;
  if (!value)
  {
    g_warning("error: invalid key %s", key);
    return g_strdup("");
  } else {
    return g_strdup(value);
  }
}
}


static void
json_array_to_garray(const gchar * json, GArray * garr)
{
  if (!json) {
    g_warning("error: Libertine returns empty result");
    return;
  }

  g_autoptr(JsonParser) parser = json_parser_new();
  g_autoptr(GError) gerr = NULL;

  json_parser_load_from_data(
      parser, json, /* length - NULL-terminated */ -1, &gerr);
  if (gerr != NULL)
  {
    g_warning("error: %s", gerr->message);
    return;
  }

  JsonNode *root = json_parser_get_root(parser);
  if (!JSON_NODE_HOLDS_ARRAY(root))
  {
    g_warning("error: Libertine returns incorrect JSON type");
    return;
  };

  JsonArray * jsonArr = json_node_get_array(root);
  json_array_foreach_element(jsonArr,
    [](JsonArray* array, guint index, JsonNode* element_node, gpointer user_data)
    {
      GArray * apps = static_cast<GArray *>(user_data);

      if (JSON_NODE_HOLDS_VALUE(element_node) &&
          json_node_get_value_type(element_node) == G_TYPE_STRING)
      {
        gchar * app_id = json_node_dup_string(element_node);
        g_array_append_val(apps, app_id);
      } else {
        g_warning("error: element at index %u is of invalid type", index);
      }
    },
  garr);
}


gchar**
libertined_list()
{
  g_autoptr(GDBusConnection) bus = sessionBus();
  g_autofree gchar * path = call(bus, "list", /* args */ NULL);

  GArray* containers = g_array_new(TRUE, TRUE, sizeof(gchar*));

  if (!path)
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(containers, FALSE);
  }

  if (!waitForFinish(bus, path))
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(containers, FALSE);
  }

  g_autofree gchar * error = lastError(bus, path);
  if (error && strlen(error) > 0)
  {
    g_warning("error: %s", error);

    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(containers, FALSE);
  }

  g_autofree gchar * json = result(bus, path);
  json_array_to_garray(json, containers);

  return (gchar**)g_array_free(containers, FALSE);
}

gchar**
libertined_list_app_ids(char const* container_id)
{
  g_autoptr(GDBusConnection) bus = sessionBus();

  g_autofree gchar * path = call(bus, "list_app_ids", g_variant_new("(s)", container_id));

  GArray* apps = g_array_new(TRUE, TRUE, sizeof(gchar*));

  if (!path)
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(apps, FALSE);
  }

  if (!waitForFinish(bus, path))
  {
    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(apps, FALSE);
  }

  g_autofree gchar * error = lastError(bus, path);
  if (error && strlen(error) > 0)
  {
    g_warning("error: %s", error);

    // XXX: downstream functions have never been documented to return NULL,
    // and some users rely on that.
    return (gchar**)g_array_free(apps, FALSE);
  }

  g_autofree gchar * json = result(bus, path);
  json_array_to_garray(json, apps);

  return (gchar**)g_array_free(apps, FALSE);
}

gchar*
libertined_container_path(char const* container_id)
{
  return container_info(container_id, "root");
}

gchar*
libertined_container_home_path(char const* container_id)
{
  return container_info(container_id, "home");
}

gchar*
libertined_container_name(char const* container_id)
{
  return container_info(container_id, "name");
}
