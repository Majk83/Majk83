#ifndef CORE_MAP_H
#define CORE_MAP_H

#include "types.h"

void map_free(Map *map);
void map_bind_portals(Map *map);
int map_save(const char *path, const Map *map);
int map_load(const char *path, Map *map);

#endif // CORE_MAP_H