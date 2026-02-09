#include "t2t/order/drop_copy.hpp"

#include <ctime>
#include <string_view>

namespace t2t::order {

namespace fix = proto::fix;

bool DropCopy::open(const std::string& path) {
    close();
    file_ = std::fopen(path.c_str(), "ab");
    return file_ != nullptr;
}

void DropCopy::close() noexcept {
    if (file_) std::fclose(file_);
    file_ = nullptr;
}

void DropCopy::write(const engine::ExecReport& r, const char (&stock)[8]) noexcept {
    if (!file_) return;
    char time_text[32] = {};
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    std::strftime(time_text, sizeof time_text, "%Y%m%d-%H:%M:%S", &utc);

    std::size_t symbol_length = 8;
    while (symbol_length > 0 && stock[symbol_length - 1] == ' ') --symbol_length;

    // FIX 4.2 OrdStatus / ExecType codes.
    char status = '0';
    if (r.type == engine::ExecType::Fill) status = r.leaves == 0 ? '2' : '1';
    if (r.type == engine::ExecType::Canceled) status = '4';
    if (r.type == engine::ExecType::Rejected) status = '8';

    encoder_.begin('8', time_text);
    encoder_.field_int(fix::tag::OrderId, r.id);
    encoder_.field_int(fix::tag::ClOrdId, r.id);
    encoder_.field_int(fix::tag::ExecId, ++exec_id_);
    encoder_.field_char(fix::tag::ExecTransType, '0');
    encoder_.field_char(fix::tag::ExecType, status);
    encoder_.field_char(fix::tag::OrdStatus, status);
    encoder_.field(fix::tag::Symbol, std::string_view(stock, symbol_length));
    encoder_.field_char(fix::tag::Side, r.side == Side::Buy ? '1' : '2');
    encoder_.field_int(fix::tag::LeavesQty, r.leaves);
    if (r.type == engine::ExecType::Fill) {
        encoder_.field_int(fix::tag::LastShares, r.qty);
        encoder_.field_price(fix::tag::LastPx, r.price);
    } else {
        encoder_.field_price(fix::tag::Price, r.price);
    }
    const std::string_view message = encoder_.finish();
    std::fwrite(message.data(), 1, message.size(), file_);
}

}  // namespace t2t::order
