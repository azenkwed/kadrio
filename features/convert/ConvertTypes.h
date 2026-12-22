#pragma once

#include "WebmConverter.h"
#include <QtQml/qqmlregistration.h>

struct ConvertTypes
{
    Q_GADGET
    QML_FOREIGN(WebmConverter)
    QML_NAMED_ELEMENT(WebmConverter)
};
