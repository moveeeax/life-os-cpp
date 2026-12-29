/**
 * @file FreelanceController.hpp
 * @brief /api/v1/freelance: the owner's freelance freelance. Clients, deals with
 *        stages (lead, negotiation, active, done, lost), the incomes and
 *        expenses of the freelance, and the months with totals per currency.
 *        A deal's next steps are tasks with its deal_id (TasksController).
 */

#pragma once

#include <functional>
#include <string>

#include <drogon/HttpController.h>

namespace Api {

using namespace drogon;

class FreelanceController : public HttpController<FreelanceController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(FreelanceController::listClients, "/api/v1/freelance/clients", Get);
    ADD_METHOD_TO(FreelanceController::createClient, "/api/v1/freelance/clients", Post);
    ADD_METHOD_TO(FreelanceController::getClient, "/api/v1/freelance/clients/{id}", Get);
    ADD_METHOD_TO(FreelanceController::updateClient, "/api/v1/freelance/clients/{id}", Patch);
    ADD_METHOD_TO(FreelanceController::deleteClient, "/api/v1/freelance/clients/{id}", Delete);
    ADD_METHOD_TO(FreelanceController::listDeals, "/api/v1/freelance/deals", Get);
    ADD_METHOD_TO(FreelanceController::createDeal, "/api/v1/freelance/deals", Post);
    ADD_METHOD_TO(FreelanceController::getDeal, "/api/v1/freelance/deals/{id}", Get);
    ADD_METHOD_TO(FreelanceController::updateDeal, "/api/v1/freelance/deals/{id}", Patch);
    ADD_METHOD_TO(FreelanceController::deleteDeal, "/api/v1/freelance/deals/{id}", Delete);
    ADD_METHOD_TO(FreelanceController::listEntries, "/api/v1/freelance/entries", Get);
    ADD_METHOD_TO(FreelanceController::createEntry, "/api/v1/freelance/entries", Post);
    ADD_METHOD_TO(FreelanceController::getEntry, "/api/v1/freelance/entries/{id}", Get);
    ADD_METHOD_TO(FreelanceController::updateEntry, "/api/v1/freelance/entries/{id}", Patch);
    ADD_METHOD_TO(FreelanceController::deleteEntry, "/api/v1/freelance/entries/{id}", Delete);
    ADD_METHOD_TO(FreelanceController::listMonths, "/api/v1/freelance/months", Get);
    ADD_METHOD_TO(FreelanceController::getMonth, "/api/v1/freelance/months/{month}", Get);
    METHOD_LIST_END

    using Callback = std::function<void(const HttpResponsePtr&)>;

    void listClients(const HttpRequestPtr& req, Callback&& callback);
    void createClient(const HttpRequestPtr& req, Callback&& callback);
    void getClient(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void updateClient(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void deleteClient(const HttpRequestPtr& req, Callback&& callback, const std::string& id);

    void listDeals(const HttpRequestPtr& req, Callback&& callback);
    void createDeal(const HttpRequestPtr& req, Callback&& callback);
    void getDeal(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void updateDeal(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void deleteDeal(const HttpRequestPtr& req, Callback&& callback, const std::string& id);

    void listEntries(const HttpRequestPtr& req, Callback&& callback);
    void createEntry(const HttpRequestPtr& req, Callback&& callback);
    void getEntry(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void updateEntry(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void deleteEntry(const HttpRequestPtr& req, Callback&& callback, const std::string& id);

    void listMonths(const HttpRequestPtr& req, Callback&& callback);
    void getMonth(const HttpRequestPtr& req, Callback&& callback, const std::string& month);
};

}  // namespace Api
