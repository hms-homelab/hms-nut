#include <gtest/gtest.h>
#include "services/DailySummaryService.h"
#include "database/DatabaseService.h"
#include "mqtt/MqttClient.h"
#include "llm_client.h"
#include <mqtt/async_client.h>
#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
#include "test_mqtt_env.h"

using namespace hms_nut;
using namespace std::chrono_literals;

namespace {

const std::string kStateTopic  = "homeassistant/sensor/hms_nut/daily_energy_summary/state";
const std::string kConfigTopic = "homeassistant/sensor/hms_nut/daily_energy_summary/config";

struct Received {
    std::string payload;
    bool retained;
};

// A plain Paho client that records what the broker delivers, with the retain
// flag. It is independent of hms_nut::MqttClient (the client under test), and
// its subscribe() waits for the SUBACK.
class Observer {
public:
    explicit Observer(const std::string& role)
        : client_(mqtt_test_url(),
                  "hms_nut_test_summary_" + role + "_" + std::to_string(::getpid())) {
        client_.set_message_callback([this](mqtt::const_message_ptr msg) {
            std::lock_guard<std::mutex> lock(mutex_);
            received_[msg->get_topic()].push_back({msg->to_string(), msg->is_retained()});
            cv_.notify_all();
        });
    }

    ~Observer() {
        try {
            if (client_.is_connected()) client_.disconnect()->wait();
        } catch (const mqtt::exception&) {
        }
    }

    void connect() {
        mqtt::connect_options opts;
        opts.set_clean_session(true);
        opts.set_user_name(mqtt_test_user());
        opts.set_password(mqtt_test_password());
        client_.connect(opts)->wait();
    }

    void subscribe(const std::string& topic) { client_.subscribe(topic, 1)->wait(); }

    // An empty retained message clears whatever the broker retains on topic.
    void clearRetained(const std::string& topic) {
        auto msg = mqtt::make_message(topic, std::string());
        msg->set_qos(1);
        msg->set_retained(true);
        client_.publish(msg)->wait();
    }

    std::optional<Received> waitFor(const std::string& topic, std::chrono::milliseconds deadline) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!cv_.wait_for(lock, deadline, [&] { return !received_[topic].empty(); })) {
            return std::nullopt;
        }
        return received_[topic].front();
    }

    std::vector<Received> on(const std::string& topic) {
        std::lock_guard<std::mutex> lock(mutex_);
        return received_[topic];
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    std::map<std::string, std::vector<Received>> received_;
    mqtt::async_client client_;  // last, so it is destroyed before what its callback uses
};

}  // namespace

class DailySummaryMqttTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Publishes to the real summary topics, so it only ever runs against
        // an explicitly configured test broker.
        SKIP_WITHOUT_TEST_BROKER();

        // Start from a broker that retains nothing on either topic.
        admin_ = std::make_unique<Observer>("admin");
        ASSERT_NO_THROW({
            admin_->connect();
            admin_->clearRetained(kStateTopic);
            admin_->clearRetained(kConfigTopic);
        });

        mqtt_ = std::make_shared<MqttClient>("test_daily_summary_mqtt");
        ASSERT_TRUE(mqtt_->connect(mqtt_test_url(), mqtt_test_user(), mqtt_test_password()));

        // Publishing needs no LLM and no database: the LLM stays disabled and
        // the database is never initialized.
        hms::LLMConfig llm;
        service_ = std::make_unique<DailySummaryService>(mqtt_, DatabaseService::getInstance(), llm);
    }

    void TearDown() override {
        service_.reset();
        if (mqtt_) mqtt_->disconnect();
        if (admin_) {
            try {
                admin_->clearRetained(kStateTopic);
                admin_->clearRetained(kConfigTopic);
            } catch (const mqtt::exception&) {
            }
        }
    }

    std::unique_ptr<Observer> admin_;
    std::shared_ptr<MqttClient> mqtt_;
    std::unique_ptr<DailySummaryService> service_;
};

// The summary is a one-shot daily result. A subscriber connected when it goes
// out gets it, but the broker must not keep it: a retained copy is replayed to
// every later subscriber, and Home Assistant subscribes afresh each time it
// starts, so an automation triggered by the state topic fired again after
// every Home Assistant restart.
TEST_F(DailySummaryMqttTest, SummaryReachesLiveSubscribersButIsNotRetained) {
    // As at service start: the discovery config goes out first.
    service_->publishDiscovery();

    Observer live("live");
    ASSERT_NO_THROW({
        live.connect();
        live.subscribe(kStateTopic);
    });

    const std::string summary =
        "Test summary " + std::to_string(::getpid()) + ": power quality excellent.";
    service_->publishSummary(summary);

    auto delivered = live.waitFor(kStateTopic, 10s);
    ASSERT_TRUE(delivered) << "a subscriber connected at publish time never got the summary";
    EXPECT_EQ(delivered->payload, summary);

    // A new subscriber, as Home Assistant is after a restart. It subscribes to
    // the state topic, then to the retained discovery config: once the config
    // arrives, the broker has already sent anything it retains for the state
    // topic. A short grace follows, so the check does not lean on that order.
    Observer fresh("fresh");
    ASSERT_NO_THROW({
        fresh.connect();
        fresh.subscribe(kStateTopic);
        fresh.subscribe(kConfigTopic);
    });
    auto config = fresh.waitFor(kConfigTopic, 10s);
    ASSERT_TRUE(config) << "a new subscriber did not get the discovery config";
    EXPECT_TRUE(config->retained) << "the discovery config must stay retained";
    std::this_thread::sleep_for(500ms);

    // Nothing is published after the fresh subscriber connects, so anything it
    // got on the state topic is a retained copy.
    auto replayed = fresh.on(kStateTopic);
    EXPECT_TRUE(replayed.empty())
        << "the broker retained the summary and replayed it to a new subscriber: \""
        << (replayed.empty() ? std::string() : replayed.front().payload) << "\"";
}
