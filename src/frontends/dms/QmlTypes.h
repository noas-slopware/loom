// QML foreign-type registrations for loom_core types so loom_core stays Qt6::Core-only.
#pragma once

#include "ListModels.h"
#include "Lyrics.h"
#include "RoonController.h"

#include <QJSEngine>
#include <QQmlEngine>
#include <QtQmlIntegration/qqmlintegration.h>

namespace loom {

struct RoonControllerForeign {
    Q_GADGET
    QML_FOREIGN(loom::RoonController)
    QML_NAMED_ELEMENT(Roon)
    QML_SINGLETON
public:
    static loom::RoonController *create(QQmlEngine *, QJSEngine *)
    {
        auto *inst = loom::RoonController::instance();
        Q_ASSERT(inst);
        QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
        return inst;
    }
};

struct LyricsForeign {
    Q_GADGET
    QML_FOREIGN(loom::Lyrics)
    QML_NAMED_ELEMENT(Lyrics)
    QML_UNCREATABLE("Roon.lyrics")
};

struct ListModelBaseForeign {
    Q_GADGET
    QML_FOREIGN(loom::ListModelBase)
    QML_NAMED_ELEMENT(ListModelBase)
    QML_UNCREATABLE("from Roon")
};

struct RowModelForeign {
    Q_GADGET
    QML_FOREIGN(loom::RowModel)
    QML_NAMED_ELEMENT(RowModel)
    QML_UNCREATABLE("from Roon")
};

struct RemotePagedModelForeign {
    Q_GADGET
    QML_FOREIGN(loom::RemotePagedModel)
    QML_NAMED_ELEMENT(RemotePagedModel)
    QML_UNCREATABLE("from Roon")
};

} // namespace loom
