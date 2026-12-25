// Plans and a DEMONSTRATION checkout. No money moves and no card, wallet or PIN is ever
// asked for. Easypaisa and JazzCash need a merchant agreement; until someone adds their
// credentials and an implementation of PaymentProvider, they report "not connected".
#include "api/App.h"

namespace sw {
struct PaymentProvider {
    virtual ~PaymentProvider() = default;
    virtual const char* key() const = 0;
    virtual const char* label() const = 0;
    virtual bool connected() const = 0;
    virtual std::string charge(uint32_t amountPkr) = 0;  // returns a payment reference or throws ApiError
};
struct DemoPayments : PaymentProvider {
    const char* key() const override { return "demo"; }
    const char* label() const override { return "Demo payment (no real money)"; }
    bool connected() const override { return true; }
    std::string charge(uint32_t) override { return "DEMO-" + hex(randomBytes(6)); }
};
struct NotConnected : PaymentProvider {
    const char *k, *l;
    NotConnected(const char* a, const char* b) : k(a), l(b) {}
    const char* key() const override { return k; }
    const char* label() const override { return l; }
    bool connected() const override { return false; }
    std::string charge(uint32_t) override {
        throw ApiError(501, "not_connected", std::string(l) + " isn't connected. It needs a merchant account.");
    }
};
static std::vector<std::shared_ptr<PaymentProvider>>& providers() {
    static std::vector<std::shared_ptr<PaymentProvider>> p{std::make_shared<DemoPayments>(),
                                                           std::make_shared<NotConnected>("easypaisa", "Easypaisa"),
                                                           std::make_shared<NotConnected>("jazzcash", "JazzCash")};
    return p;
}
static const struct {
    const char* name;
    uint32_t pkr;
    int mult;
} PLANS[] = {{"Free", 0, 1}, {"Student", 99, 2}, {"Premium", 249, 5}};

void App::billingRoutes(httplib::Server& s) {
    on(s, "GET", "/plans", Access::Anyone, [this](Ctx&) {
        json a = json::array(), p = json::array();
        for (int i = 0; i < 3; ++i)
            a.push_back({{"id", i},
                         {"name", PLANS[i].name},
                         {"pkrPerMonth", PLANS[i].pkr},
                         {"multiplier", PLANS[i].mult},
                         {"uploads", store.config[UploadLimit] * PLANS[i].mult},
                         {"messages", store.config[MessageLimit] * PLANS[i].mult},
                         {"searches", store.config[SearchLimit] * PLANS[i].mult}});
        for (auto& x : providers())
            p.push_back({{"key", x->key()}, {"label", x->label()}, {"connected", x->connected()}});
        return json{{"plans", a}, {"providers", p}, {"demo", true}};
    });
    on(s, "GET", "/subscription", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        const User& u = *store.users.get(c.user);
        json b = json::array();
        auto& ids = store.billsByUser.of(c.user);
        for (size_t i = ids.size(); i-- > 0;) {
            auto& x = *store.bills.get(ids[i]);
            b.push_back({{"atMs", x.atMs},
                         {"plan", PLANS[x.plan].name},
                         {"amountPkr", x.amountPkr},
                         {"provider", x.provider},
                         {"reference", x.reference}});
        }
        bool on = u.plan && u.planUntil > nowMs();
        bool renews = on && !(u.plan & 0x80);
        return json{
            {"plan", on ? u.plan & 0x7f : 0}, {"until", on ? u.planUntil : 0}, {"renews", renews}, {"history", b}};
    });
    on(s, "POST", "/subscription", Access::SignedIn, [this](Ctx& c) {
        uint32_t plan = c.num("plan");
        if (plan < 1 || plan > 2) throw badInput("Pick the Student or Premium plan.");
        std::string pr = c.str("provider", 1, 16, "Payment method");
        if (plan == 1) {
            std::string e = lower(c.str("studentEmail", 1, 100, "University email"));
            size_t at = e.find('@');
            if (at == std::string::npos || at == 0 || e.size() < 7 || e.compare(e.size() - 7, 7, ".edu.pk") != 0)
                throw badInput(
                    "Use a university address ending in .edu.pk. (The demo checks its format only, and doesn't keep "
                    "it.)");
        }
        std::shared_ptr<PaymentProvider> p;
        for (auto& x : providers())
            if (pr == x->key()) p = x;
        if (!p) throw badInput("Unknown payment method.");
        std::string ref = p->charge(PLANS[plan].pkr);
        return queue->submit([&] {
            User u = *store.users.get(c.user);
            uint64_t now = nowMs();
            bool same = (u.plan & 0x7f) == plan && u.planUntil > now;
            u.planUntil = (same ? u.planUntil : now) + 30ull * 86400000;
            u.plan = static_cast<uint8_t>(plan);
            Bill b;
            b.user = c.user;
            b.plan = u.plan;
            b.amountPkr = PLANS[plan].pkr;
            b.atMs = now;
            b.provider = pr;
            b.reference = ref;
            Txn t(store, Event::Plan, c.user, plan);
            t.put(store.users, c.user, u);
            uint32_t id = t.add(store.bills, b);
            t.onCommit([&, id] { store.billsByUser.add(c.user, id); });
            t.commit();
            return json{{"ok", true}, {"reference", ref}, {"until", u.planUntil}};
        });
    });
    on(s, "POST", "/subscription/cancel", Access::SignedIn,
       [this](Ctx& c) {  // keeps what was paid for until it runs out
           return queue->submit([&] {
               User u = *store.users.get(c.user);
               if (!u.plan || u.planUntil <= nowMs()) throw badInput("You're on the Free plan already.");
               u.plan |= 0x80;
               Txn t(store, Event::Plan, c.user, 0, 0, "cancelled");
               t.put(store.users, c.user, u);
               t.commit();
               return json{{"ok", true}, {"until", u.planUntil}};
           });
       });
}
}  // namespace sw
