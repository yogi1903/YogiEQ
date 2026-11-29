#pragma once
#include <QString>

enum class DefaultRoute { Unavailable, AlreadyDefault, Available };

DefaultRoute queryVirtualDefault();
QString makeVirtualDefault();
