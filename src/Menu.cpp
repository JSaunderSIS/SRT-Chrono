#include "Menu.h"
#include "Ui.h"

void Menu::close() {
    if (manager_) manager_->close();
}

// ------------------------------------------------------------ MenuManager

void MenuManager::open(MenuPtr menu) {
    if (menu) pending_.push_back({OpType::Push, std::move(menu)});
}

void MenuManager::close() { pending_.push_back({OpType::Pop, nullptr}); }
void MenuManager::closeAll() { pending_.push_back({OpType::PopAll, nullptr}); }

void MenuManager::applyPending(uint32_t now) {
    // onOpen() may enqueue new operations - process them until the queue is empty
    while (!pending_.empty()) {
        std::vector<Op> ops;
        ops.swap(pending_);

        for (auto& op : ops) {
            switch (op.type) {
                case OpType::Push:
                    op.menu->manager_ = this;
                    stack_.push_back(op.menu);
                    acc_          = 0;
                    lastActivity_ = now;
                    op.menu->onOpen(now);
                    break;
                case OpType::Pop:
                    if (!stack_.empty()) stack_.pop_back();
                    acc_          = 0;
                    lastActivity_ = now;
                    break;
                case OpType::PopAll:
                    stack_.clear();
                    acc_ = 0;
                    break;
            }
        }
    }
}

void MenuManager::rotate(int32_t transitions, uint32_t now) {
    if (stack_.empty()) {
        acc_ = 0;
        return;
    }
    if (transitions == 0) return;

    lastActivity_ = now;
    acc_ += transitions;

    MenuPtr           top = stack_.back(); // keep ownership during call
    constexpr int32_t N   = cfg::ENCODER_TRANSITIONS_PER_MOVE;
    while (acc_ >= N) {
        acc_ -= N;
        top->onRotate(+1, now);
    }
    while (acc_ <= -N) {
        acc_ += N;
        top->onRotate(-1, now);
    }

    applyPending(now);
}

void MenuManager::select(uint32_t now) {
    if (stack_.empty()) return;
    lastActivity_ = now;
    MenuPtr top   = stack_.back();
    top->onSelect(now);
    applyPending(now);
}

void MenuManager::back(uint32_t now) {
    if (stack_.empty()) return;
    lastActivity_ = now;
    MenuPtr top   = stack_.back();
    top->onBack(now);
    applyPending(now);
}

void MenuManager::update(uint32_t now) {
    applyPending(now);

    if (stack_.empty()) return;
    const uint32_t timeout = stack_.back()->timeoutMs();
    if (timeout != 0 && now - lastActivity_ >= timeout) {
        // Serial.println("Menu timeout");
        stack_.clear();
        acc_ = 0;
    }
}

void MenuManager::draw(Ui& ui) {
    if (!stack_.empty()) stack_.back()->draw(ui);
}
