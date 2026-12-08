#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace strafe::editor {

// Undo and redo for a document, as whole copies of it, and whether it differs
// from what was saved.
//
// Each version has a revision. An edit gives it a new one, and undo and redo
// bring back the one they restore, so unsaved compares it with the revision
// that was saved.
template <typename T> class UndoHistory {
public:
  // Forgets the history, with value as saved.
  void reset(const T &value) {
    revision_ = saved_revision_ = ++next_revision_;
    committed_ = {.value = value, .revision = revision_};
    undo_.clear();
    redo_.clear();
  }

  // After value changed, or an edit to it ended. An edit that takes several
  // frames, like a drag, is one undo step once it ends.
  void edited(const T &value, bool changed, bool finished) {
    if (changed && revision_ == committed_.revision) {
      revision_ = ++next_revision_;
    }
    if (finished && revision_ != committed_.revision) {
      undo_.push_back(std::move(committed_));
      committed_ = {.value = value, .revision = revision_};
      redo_.clear();
    }
  }

  // value came from the file, changed by another program. It's one undo
  // step, so the version before stays one undo away, and it's saved, since
  // the file holds it.
  void loaded(const T &value) {
    undo_.push_back(std::move(committed_));
    revision_ = saved_revision_ = ++next_revision_;
    committed_ = {.value = value, .revision = revision_};
    redo_.clear();
  }

  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }

  // Sets value to the version before. False when there's none.
  bool undo(T &value) { return step(undo_, redo_, value); }
  bool redo(T &value) { return step(redo_, undo_, value); }

  bool unsaved() const { return revision_ != saved_revision_; }
  void saved() { saved_revision_ = revision_; }
  // Names the current version, which changes with every edit, undo and redo.
  uint64_t revision() const { return revision_; }

private:
  struct Snapshot {
    T value;
    uint64_t revision = 0;
  };

  bool step(std::vector<Snapshot> &from, std::vector<Snapshot> &to, T &value) {
    if (from.empty()) {
      return false;
    }
    to.push_back(std::move(committed_));
    committed_ = std::move(from.back());
    from.pop_back();
    value = committed_.value;
    revision_ = committed_.revision;
    return true;
  }

  uint64_t revision_ = 0;
  uint64_t saved_revision_ = 0;
  uint64_t next_revision_ = 0;
  // The version after the last edit that ended, which the next one undoes to.
  Snapshot committed_;
  std::vector<Snapshot> undo_;
  std::vector<Snapshot> redo_;
};

} // namespace strafe::editor
