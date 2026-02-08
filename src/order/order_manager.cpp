#include "t2t/order/order_manager.hpp"

#include <cstring>

namespace t2t::order {

using engine::ExecReport;
using engine::ExecType;
using proto::ouch::ReplyType;

Order* OrderManager::lookup(ClientOrderId id) noexcept {
    Order& o = orders_[id % kCapacity];
    return o.state != State::Free && o.id == id ? &o : nullptr;
}

const Order* OrderManager::find(ClientOrderId id) const noexcept {
    const Order& o = orders_[id % kCapacity];
    return o.state != State::Free && o.id == id ? &o : nullptr;
}

std::uint16_t OrderManager::create(const engine::OrderCommand& c, const char (&stock)[8],
                                   std::byte* out) noexcept {
    Order& slot = orders_[c.id % kCapacity];
    if (slot.state != State::Free && slot.state != State::Done) return 0;
    slot = Order{c.id, c.locate, c.side, State::PendingNew, c.price, c.qty, 0, 0};

    proto::ouch::EnterOrder enter;
    enter.id = c.id;
    enter.side = c.side;
    enter.shares = c.qty;
    std::memcpy(enter.stock, stock, sizeof enter.stock);
    enter.price = c.price;
    ++stats_.sent;
    return proto::ouch::encode(out, enter);
}

std::uint16_t OrderManager::cancel(ClientOrderId id, std::byte* out) noexcept {
    Order* o = lookup(id);
    if (!o || (o->state != State::Live && o->state != State::PendingNew)) return 0;
    o->state = State::PendingCancel;
    return proto::ouch::encode(out, proto::ouch::CancelOrder{id, 0});
}

bool OrderManager::on_reply(const proto::ouch::Reply& r, ExecReport& report) noexcept {
    Order* o = lookup(r.id);
    if (!o || o->state == State::Done) {
        ++stats_.unknown;
        return false;
    }
    report = ExecReport{ExecType::Accepted, o->id, o->locate, o->side, 0, o->leaves(), o->price};
    switch (r.type) {
        case ReplyType::Accepted:
            if (o->state == State::PendingNew) o->state = State::Live;
            ++stats_.accepted;
            return true;
        case ReplyType::Executed: {
            const Qty qty = r.shares < o->leaves() ? r.shares : o->leaves();
            o->filled += qty;
            if (o->filled == o->qty) o->state = State::Done;
            report.type = ExecType::Fill;
            report.qty = qty;
            report.leaves = o->leaves();
            report.price = r.price;
            ++stats_.fills;
            return true;
        }
        case ReplyType::Canceled: {
            const Qty qty = r.shares < o->leaves() ? r.shares : o->leaves();
            o->qty -= qty;
            report.type = ExecType::Canceled;
            report.qty = qty;
            if (o->filled == o->qty) o->state = State::Done;
            report.leaves = o->leaves();
            ++stats_.canceled;
            return true;
        }
        case ReplyType::Rejected:
            report.type = ExecType::Rejected;
            report.qty = o->leaves();
            report.leaves = 0;
            o->state = State::Done;
            ++stats_.rejected;
            return true;
        case ReplyType::Replaced:
            return false;  // this strategy never replaces
    }
    return false;
}

bool OrderManager::fail(ClientOrderId id, ExecReport& report) noexcept {
    Order* o = lookup(id);
    if (!o || o->state == State::Done) return false;
    report = ExecReport{ExecType::Rejected, o->id, o->locate, o->side, o->leaves(), 0, o->price};
    o->state = State::Done;
    ++stats_.rejected;
    return true;
}

}  // namespace t2t::order
