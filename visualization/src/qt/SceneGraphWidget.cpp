#include "balsa/visualization/qt/SceneGraphWidget.hpp"
#include "balsa/visualization/qt/SceneGraphModel.hpp"

// Qt defines 'emit' as a macro, which conflicts with TBB's
// tbb::profiling::emit().  Undefine it before pulling in headers
// that transitively include TBB (via zipper <execution>), then restore it.
#undef emit

#include "balsa/scene_graph/Object.hpp"
#include "balsa/scene_graph/Camera.hpp"
#include "balsa/scene_graph/BasicShading.hpp"
#include "balsa/scene_graph/MeshInstance.hpp"
#include "balsa/scene_graph/lighting.hpp"
#include "balsa/visualization/vulkan/mesh_scene.hpp"

// Restore Qt's emit macro (expands to nothing, but needed for readability).
#define emit

#include <algorithm>
#include <format>
#include <utility>
#include <vector>

#include <QBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QTreeView>

namespace balsa::visualization::qt {

namespace sg = ::balsa::scene_graph;

// ── Construction / Destruction ──────────────────────────────────────

SceneGraphWidget::SceneGraphWidget(QWidget *parent)
  : QWidget(parent) {
    build_ui();
}

SceneGraphWidget::~SceneGraphWidget() = default;

// ── Public API ──────────────────────────────────────────────────────

void SceneGraphWidget::set_root(sg::Object *root) {
    _model->set_root(root);
    _tree->expandAll();
}

void SceneGraphWidget::refresh() {
    _model->refresh();
    _tree->expandAll();
}

sg::Object *SceneGraphWidget::selected_object() const {
    auto idx = _tree->currentIndex();
    return SceneGraphModel::object_from_index(idx);
}

void SceneGraphWidget::select_object(sg::Object *obj) {
    if (!obj) {
        _tree->clearSelection();
        return;
    }
    auto idx = _model->index_for_object(obj);
    if (idx.isValid()) {
        _tree->setCurrentIndex(idx);
    }
}

// ── Build UI ────────────────────────────────────────────────────────

void SceneGraphWidget::build_ui() {
    auto *root_layout = new QVBoxLayout(this);
    root_layout->setContentsMargins(4, 4, 4, 4);

    build_toolbar(this, root_layout);
    build_tree(this, root_layout);
}

void SceneGraphWidget::build_toolbar(QWidget *parent, QBoxLayout *layout) {
    auto *toolbar = new QHBoxLayout;

    _add_empty_btn = new QPushButton("+ Empty", parent);
    _add_mesh_btn = new QPushButton("+ Mesh", parent);
    _add_camera_btn = new QPushButton("+ Camera", parent);
    // New lights go to the scene's light collection.
    _add_light_btn = new QPushButton("+ Light", parent);
    auto *light_menu = new QMenu(_add_light_btn);
    for (const auto &shape : sg::Light::shapes()) {
        const auto name = sg::Light::name(shape);
        connect(light_menu->addAction(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()))),
                &QAction::triggered, this, [this, shape] { on_add_light(shape, nullptr); });
    }
    _add_light_btn->setMenu(light_menu);
    _delete_btn = new QPushButton("Delete", parent);
    _delete_btn->setEnabled(false);

    toolbar->addWidget(_add_empty_btn);
    toolbar->addWidget(_add_mesh_btn);
    toolbar->addWidget(_add_camera_btn);
    toolbar->addWidget(_add_light_btn);
    toolbar->addWidget(_delete_btn);
    toolbar->addStretch();

    layout->addLayout(toolbar);

    connect(_add_empty_btn, &QPushButton::clicked, this, &SceneGraphWidget::on_add_empty);
    connect(_add_mesh_btn, &QPushButton::clicked, this, &SceneGraphWidget::on_add_mesh);
    connect(_add_camera_btn, &QPushButton::clicked, this, &SceneGraphWidget::on_add_camera);
    connect(_delete_btn, &QPushButton::clicked, this, &SceneGraphWidget::on_delete);
}

void SceneGraphWidget::build_tree(QWidget *parent, QBoxLayout *layout) {
    _model = new SceneGraphModel(this);

    _tree = new QTreeView(parent);
    _tree->setModel(_model);
    _tree->setSelectionMode(QAbstractItemView::SingleSelection);
    _tree->setDragEnabled(true);
    _tree->setAcceptDrops(true);
    _tree->setDropIndicatorShown(true);
    _tree->setDragDropMode(QAbstractItemView::InternalMove);
    _tree->setContextMenuPolicy(Qt::CustomContextMenu);
    _tree->setEditTriggers(QAbstractItemView::DoubleClicked
                           | QAbstractItemView::EditKeyPressed);

    // Column sizing.
    _tree->header()->setStretchLastSection(false);
    _tree->header()->setSectionResizeMode(SceneGraphModel::ColName,
                                          QHeaderView::Stretch);
    _tree->header()->setSectionResizeMode(SceneGraphModel::ColVisible,
                                          QHeaderView::ResizeToContents);
    _tree->header()->setSectionResizeMode(SceneGraphModel::ColSelectable,
                                          QHeaderView::ResizeToContents);

    layout->addWidget(_tree);

    // Install event filter on the viewport to detect clicks on empty space.
    _tree->viewport()->installEventFilter(this);

    connect(_tree->selectionModel(), &QItemSelectionModel::currentChanged, this, &SceneGraphWidget::on_selection_changed);
    connect(_tree, &QTreeView::customContextMenuRequested, this, &SceneGraphWidget::on_context_menu);
    connect(_model, &SceneGraphModel::structure_changed, this, &SceneGraphWidget::on_model_structure_changed);
}

// ── Event filter: deselect on click in empty space ──────────────────

bool SceneGraphWidget::eventFilter(QObject *watched, QEvent *event) {
    if (watched == _tree->viewport() && event->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(event);
        auto idx = _tree->indexAt(me->pos());
        if (!idx.isValid()) {
            // Clicked on empty space — clear the selection.
            _tree->clearSelection();
            _tree->setCurrentIndex(QModelIndex());
            emit object_selected(nullptr);
            // Don't consume — let normal mouse handling proceed.
        }
    }
    return QWidget::eventFilter(watched, event);
}

// ── Slots: selection ────────────────────────────────────────────────

void SceneGraphWidget::on_selection_changed() {
    auto *obj = selected_object();
    _delete_btn->setEnabled(obj != nullptr);
    emit object_selected(obj);
}

void SceneGraphWidget::on_model_structure_changed() {
    emit scene_changed();
}

// ── Slots: toolbar / context menu ───────────────────────────────────

void SceneGraphWidget::on_add_empty() {
    auto *parent_obj = selected_object();
    auto *child = _model->add_child(parent_obj, "Empty");
    if (child) {
        select_object(child);
    }
    emit scene_changed();
}

void SceneGraphWidget::on_add_mesh() {
    auto *parent_obj = selected_object();
    auto *child = _model->add_child(parent_obj, "Mesh");
    if (child) {
        child->emplace_feature<sg::MeshInstance>(
            std::make_shared<sg::MeshGeometry>());
        child->emplace_feature<sg::BasicShading>();
        select_object(child);
    }
    emit scene_changed();
}

void SceneGraphWidget::on_add_camera() {
    auto *parent_obj = selected_object();
    auto *child = _model->add_child(parent_obj, "Camera");
    if (child) {
        child->emplace_feature<sg::Camera>();
        select_object(child);
    }
    emit scene_changed();
}

void SceneGraphWidget::on_add_light(sg::Light::Shape shape, sg::Object *parent_obj) {
    if (!parent_obj && _scene) parent_obj = &_scene->light_collection();
    auto *child = _model->add_child(parent_obj, std::format("{} Light", sg::Light::name(shape)));
    if (child) {
        // At the active camera, so it lights what is in view.
        sg::place_light(*child, shape,
                        _scene ? _scene->active_camera_object().world_transform()
                               : child->world_transform());
        select_object(child);
    }
    emit scene_changed();
}

void SceneGraphWidget::on_delete() {
    auto *obj = selected_object();
    if (!obj) return;
    _model->remove_object(obj);
    emit scene_changed();
}

void SceneGraphWidget::on_duplicate() {
    auto *obj = selected_object();
    if (!obj) return;
    auto *dup = _model->duplicate_object(obj);
    if (dup) {
        select_object(dup);
    }
    emit scene_changed();
}

// ── Context menu ────────────────────────────────────────────────────

void SceneGraphWidget::on_context_menu(const QPoint &pos) {
    auto idx = _tree->indexAt(pos);
    auto *obj = SceneGraphModel::object_from_index(idx);

    QMenu menu(this);

    auto *add_child_action = menu.addAction("Add Child (Empty)");
    auto *add_mesh_action = menu.addAction("Add Child (Mesh)");
    auto *add_camera_action = menu.addAction("Add Child (Camera)");
    auto *light_menu = menu.addMenu("Add Child (Light)");
    std::vector<std::pair<QAction *, sg::Light::Shape>> light_actions;
    for (const auto &shape : sg::Light::shapes()) {
        const auto name = sg::Light::name(shape);
        light_actions.emplace_back(
            light_menu->addAction(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()))),
            shape);
    }
    menu.addSeparator();

    QAction *rename_action = nullptr;
    QAction *delete_action = nullptr;
    QAction *duplicate_action = nullptr;
    QAction *look_through_action = nullptr;
    QAction *make_camera_action = nullptr;
    QAction *revert_camera_action = nullptr;

    if (obj) {
        // Camera-specific: Look Through / Revert; others can become one.
        if (!obj->find_feature<sg::Camera>()) {
            make_camera_action = menu.addAction("Make Camera");
            menu.addSeparator();
        } else {
            look_through_action = menu.addAction("Look Through Camera");
            revert_camera_action = menu.addAction("Back to Viewport");
            menu.addSeparator();
        }

        rename_action = menu.addAction("Rename");
        duplicate_action = menu.addAction("Duplicate");
        menu.addSeparator();
        delete_action = menu.addAction("Delete");
    }

    auto *chosen = menu.exec(_tree->viewport()->mapToGlobal(pos));
    if (!chosen) return;

    if (chosen == add_child_action) {
        on_add_empty();
    } else if (chosen == add_mesh_action) {
        on_add_mesh();
    } else if (chosen == add_camera_action) {
        on_add_camera();
    } else if (const auto it = std::ranges::find(light_actions, chosen,
                                                 &std::pair<QAction *, sg::Light::Shape>::first);
               it != light_actions.end()) {
        on_add_light(it->second, selected_object());
    } else if (chosen == make_camera_action && obj) {
        if (_scene) {
            _scene->make_camera(*obj); // the viewport's lens
        } else {
            obj->emplace_feature<sg::Camera>();
        }
        refresh();          // the icon changes
        select_object(obj); // shows the camera's parameters
        emit scene_changed();
    } else if (chosen == look_through_action && obj) {
        select_object(obj); // shows the camera's parameters
        emit camera_activated(obj);
    } else if (chosen == revert_camera_action && obj) {
        emit camera_activated(nullptr);
    } else if (chosen == rename_action && obj) {
        // Trigger inline editing on the name column.
        auto name_idx = _model->index_for_object(obj);
        if (name_idx.isValid()) {
            _tree->edit(name_idx);
        }
    } else if (chosen == duplicate_action && obj) {
        on_duplicate();
    } else if (chosen == delete_action && obj) {
        on_delete();
    }
}

}// namespace balsa::visualization::qt
