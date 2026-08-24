#include "document_store/document_store.h"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>

using docstore::AggregationPipeline;
using docstore::DocumentStore;
using docstore::DocumentStoreConfig;
using docstore::Json;
using docstore::Query;
using docstore::Update;

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------

static void log(const std::string& msg) {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto t   = system_clock::to_time_t(now);
    const auto ms  = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
    char buf[20];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", std::localtime(&t));
    std::cout << "[" << buf << "." << std::setfill('0') << std::setw(3) << ms << "] "
              << msg << "\n" << std::flush;
}

// ---------------------------------------------------------------------------
// Query deserialisation — convert JSON filter object to Query tree
// ---------------------------------------------------------------------------

static Query queryFromJson(const Json& filter);

static Query leafFromFieldOp(const std::string& field, const std::string& op, const Json& val) {
    if (op == "$eq")  return Query::eq (field, val);
    if (op == "$ne")  return Query::ne (field, val);
    if (op == "$lt")  return Query::lt (field, val);
    if (op == "$lte") return Query::lte(field, val);
    if (op == "$gt")  return Query::gt (field, val);
    if (op == "$gte") return Query::gte(field, val);
    if (op == "$in")  return Query::in (field, val.get<std::vector<Json>>());
    if (op == "$nin") return Query::nin(field, val.get<std::vector<Json>>());
    if (op == "$exists") return Query::exists(field, val.get<bool>());
    if (op == "$type")   return Query::type(field, val.get<std::string>());
    throw std::invalid_argument("unknown operator: " + op);
}

static Query queryFromJson(const Json& filter) {
    if (!filter.is_object() || filter.empty())
        return Query::gte("_id", "");  // match-all

    if (filter.contains("$and")) {
        std::vector<Query> children;
        for (const auto& c : filter["$and"]) children.push_back(queryFromJson(c));
        return Query::and_(std::move(children));
    }
    if (filter.contains("$or")) {
        std::vector<Query> children;
        for (const auto& c : filter["$or"]) children.push_back(queryFromJson(c));
        return Query::or_(std::move(children));
    }
    if (filter.contains("$nor")) {
        std::vector<Query> children;
        for (const auto& c : filter["$nor"]) children.push_back(queryFromJson(c));
        return Query::nor(std::move(children));
    }
    if (filter.contains("$not"))
        return Query::not_(queryFromJson(filter["$not"]));

    std::vector<Query> clauses;
    for (const auto& [field, expr] : filter.items()) {
        if (expr.is_object()) {
            for (const auto& [op, val] : expr.items())
                clauses.push_back(leafFromFieldOp(field, op, val));
        } else {
            clauses.push_back(Query::eq(field, expr));
        }
    }
    if (clauses.size() == 1) return clauses.front();
    return Query::and_(std::move(clauses));
}

// ---------------------------------------------------------------------------
// Update deserialisation
// ---------------------------------------------------------------------------

static Update updateFromJson(const Json& body) {
    std::vector<Update> parts;
    if (body.contains("$set"))         parts.push_back(Update::set(body["$set"]));
    if (body.contains("$unset")) {
        std::vector<std::string> fields;
        for (const auto& [k, v] : body["$unset"].items()) fields.push_back(k);
        parts.push_back(Update::unset(fields));
    }
    if (body.contains("$setOnInsert")) parts.push_back(Update::setOnInsert(body["$setOnInsert"]));
    if (body.contains("$rename"))      parts.push_back(Update::rename(body["$rename"]));
    if (body.contains("$inc"))         parts.push_back(Update::inc(body["$inc"]));
    if (body.contains("$mul"))         parts.push_back(Update::mul(body["$mul"]));
    if (body.contains("$min"))         parts.push_back(Update::min(body["$min"]));
    if (body.contains("$max"))         parts.push_back(Update::max(body["$max"]));
    if (body.contains("$currentDate")) {
        std::vector<std::string> fields;
        for (const auto& [k, v] : body["$currentDate"].items()) fields.push_back(k);
        parts.push_back(Update::currentDate(fields));
    }
    if (parts.empty()) throw std::invalid_argument("no recognised update operator");
    return Update::combine(std::move(parts));
}

// ---------------------------------------------------------------------------
// Aggregation pipeline deserialisation
// ---------------------------------------------------------------------------

static AggregationPipeline pipelineFromJson(const Json& stages) {
    AggregationPipeline pipeline;
    if (!stages.is_array()) return pipeline;
    for (const auto& stage : stages) {
        if (stage.contains("$count"))
            pipeline.count(stage["$count"].get<std::string>());
        else if (stage.contains("$group")) {
            const auto& g = stage["$group"];
            pipeline.group(g.value("by", "_id"),
                           g.value("accumulator", "sum"),
                           g.value("field", ""));
        }
        else if (stage.contains("$sort")) {
            const auto& s = stage["$sort"];
            pipeline.sort(s.value("field", "_id"), s.value("ascending", true));
        }
        else if (stage.contains("$limit"))
            pipeline.limit(stage["$limit"].get<std::size_t>());
        else if (stage.contains("$skip"))
            pipeline.skip(stage["$skip"].get<std::size_t>());
        else if (stage.contains("$project")) {
            const auto& p = stage["$project"];
            pipeline.project(p.value("fields", std::vector<std::string>{}),
                             p.value("exclude", false));
        }
    }
    return pipeline;
}

// ---------------------------------------------------------------------------
// Response helpers
// ---------------------------------------------------------------------------

static void ok(httplib::Response& res, Json body) {
    res.status = 200;
    res.set_content(body.dump(), "application/json");
}

static void created(httplib::Response& res, Json body) {
    res.status = 201;
    res.set_content(body.dump(), "application/json");
}

static void notFound(httplib::Response& res, const std::string& id) {
    res.status = 404;
    res.set_content(Json{{"error", "not found"}, {"id", id}}.dump(), "application/json");
}

static void badRequest(httplib::Response& res, const std::string& msg) {
    res.status = 400;
    res.set_content(Json{{"error", msg}}.dump(), "application/json");
}

static void serverError(httplib::Response& res, const std::string& msg) {
    res.status = 500;
    res.set_content(Json{{"error", msg}}.dump(), "application/json");
}

static Json parseBody(const httplib::Request& req, httplib::Response& res, bool& ok_flag) {
    try {
        auto j = Json::parse(req.body);
        ok_flag = true;
        return j;
    } catch (const std::exception& e) {
        badRequest(res, std::string("invalid JSON: ") + e.what());
        ok_flag = false;
        return {};
    }
}

// ---------------------------------------------------------------------------
// Query log — persisted into the store under "qlog:<ns>" keys
// ---------------------------------------------------------------------------

static void writeQueryLog(DocumentStore& store,
                          const std::string& method,
                          const std::string& path,
                          const Json& body,
                          int status,
                          long long ms) {
    using namespace std::chrono;
    const auto ns = duration_cast<nanoseconds>(
        system_clock::now().time_since_epoch()).count();
    // Zero-pad to 19 digits so lexicographic order == chronological order
    char id_buf[32];
    std::snprintf(id_buf, sizeof(id_buf), "qlog:%019ld", ns);
    Json entry;
    entry["_id"]    = id_buf;
    entry["method"] = method;
    entry["path"]   = path;
    entry["status"] = status;
    entry["ms"]     = ms;
    if (!body.is_null()) entry["body"] = body;
    try { store.insertOrReplace(entry); }
    catch (...) { /* never let logging crash the request */ }
}

// ---------------------------------------------------------------------------
// Route registration
// ---------------------------------------------------------------------------

static void registerRoutes(httplib::Server& svr, DocumentStore& store,
                           const std::string& dataDir) {

    svr.set_logger([](const httplib::Request& req, const httplib::Response& res) {
        log(req.method + " " + req.path + " " + std::to_string(res.status));
    });

    // CORS pre-flight
    svr.Options(".*", [](const httplib::Request&, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin",  "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, PATCH, DELETE, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type");
        res.status = 204;
    });

    auto cors = [](httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
    };

    // GET /health
    svr.Get("/health", [&cors](const httplib::Request&, httplib::Response& res) {
        cors(res);
        ok(res, {{"status", "ok"}});
    });

    // POST /documents
    svr.Post("/documents", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        bool ok_flag;
        auto body = parseBody(req, res, ok_flag);
        if (!ok_flag) return;
        const auto t0 = std::chrono::steady_clock::now();
        try {
            if (!body.contains("_id")) { badRequest(res, "_id field is required"); return; }
            const bool success = store.insertOrReplace(body);
            if (success) created(res, {{"ok", true}, {"_id", body["_id"]}});
            else serverError(res, "write failed");
        } catch (const std::exception& e) { serverError(res, e.what()); }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        writeQueryLog(store, "POST", "/documents", body, res.status, ms);
    });

    // GET /documents/:id
    svr.Get(R"(/documents/([^/]+))", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        const std::string id = req.matches[1];
        try {
            auto doc = store.findById(id);
            if (doc) ok(res, *doc);
            else notFound(res, id);
        } catch (const std::exception& e) { serverError(res, e.what()); }
    });

    // PATCH /documents/:id
    svr.Patch(R"(/documents/([^/]+))", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        const std::string id = req.matches[1];
        bool ok_flag;
        auto body = parseBody(req, res, ok_flag);
        if (!ok_flag) return;
        const auto t0 = std::chrono::steady_clock::now();
        try {
            auto update = updateFromJson(body);
            const bool success = store.applyUpdate(id, update);
            if (success) {
                auto doc = store.findById(id);
                ok(res, doc ? *doc : Json{{"ok", true}});
            } else serverError(res, "update failed");
        } catch (const std::exception& e) { badRequest(res, e.what()); }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        writeQueryLog(store, "PATCH", "/documents/" + id, body, res.status, ms);
    });

    // DELETE /documents/:id
    svr.Delete(R"(/documents/([^/]+))", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        const std::string id = req.matches[1];
        const auto t0 = std::chrono::steady_clock::now();
        try {
            const bool success = store.deleteOne(id);
            ok(res, {{"ok", success}, {"_id", id}});
        } catch (const std::exception& e) { serverError(res, e.what()); }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        writeQueryLog(store, "DELETE", "/documents/" + id, Json{}, res.status, ms);
    });

    // GET /query-history
    svr.Get("/query-history", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        try {
            const std::size_t limit = [&]() -> std::size_t {
                if (req.has_param("limit")) {
                    try { return static_cast<std::size_t>(std::stoul(req.get_param_value("limit"))); }
                    catch (...) {}
                }
                return 100;
            }();
            AggregationPipeline pipeline;
            pipeline.sort("_id", false);
            pipeline.limit(limit);
            auto docs = store.aggregate(
                Query::and_({ Query::gte("_id", "qlog:"), Query::lt("_id", "qlog;") }),
                pipeline);
            ok(res, Json(docs));
        } catch (const std::exception& e) { serverError(res, e.what()); }
    });

    // POST /documents/query
    svr.Post("/documents/query", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        bool ok_flag;
        auto body = parseBody(req, res, ok_flag);
        if (!ok_flag) return;
        const auto t0 = std::chrono::steady_clock::now();
        try {
            const auto filter   = body.value("filter",   Json::object());
            const auto pipeline = body.value("pipeline", Json::array());
            auto query = queryFromJson(filter);
            std::vector<Json> docs;
            if (pipeline.empty()) {
                docs = store.find(query);
            } else {
                docs = store.aggregate(query, pipelineFromJson(pipeline));
            }
            ok(res, Json(docs));
        } catch (const std::exception& e) { badRequest(res, e.what()); }
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        // Don't log internal qlog/stats queries to avoid infinite recursion
        const auto filter = body.value("filter", Json::object());
        const bool isInternal = filter.contains("_id") && filter["_id"].is_object() &&
            filter["_id"].value("$gte", std::string{}).rfind("qlog:", 0) == 0;
        const bool noLog = body.value("noLog", false);
        if (!isInternal && !noLog) writeQueryLog(store, "POST", "/documents/query", body, res.status, ms);
    });

    // DELETE /documents
    svr.Delete("/documents", [&store, &cors](const httplib::Request& req, httplib::Response& res) {
        cors(res);
        bool ok_flag;
        auto body = parseBody(req, res, ok_flag);
        if (!ok_flag) return;
        try {
            const auto filter = body.value("filter", Json::object());
            auto query = queryFromJson(filter);
            const std::size_t count = store.deleteMany(query);
            ok(res, {{"ok", true}, {"deletedCount", count}});
        } catch (const std::exception& e) { serverError(res, e.what()); }
    });

    // POST /compact
    svr.Post("/compact", [&store, &cors](const httplib::Request&, httplib::Response& res) {
        cors(res);
        try {
            store.compact();
            ok(res, {{"ok", true}});
        } catch (const std::exception& e) { serverError(res, e.what()); }
    });

    // GET /stats
    svr.Get("/stats", [&store, &cors, &dataDir](const httplib::Request&, httplib::Response& res) {
        cors(res);
        try {
            const std::filesystem::path root(dataDir);

            // WAL
            std::uintmax_t walBytes = 0;
            const auto walPath = root / "wal.log";
            if (std::filesystem::exists(walPath))
                walBytes = std::filesystem::file_size(walPath);

            // SST segments
            Json segments = Json::array();
            std::uintmax_t totalSstBytes = 0;
            if (std::filesystem::exists(root)) {
                std::vector<std::filesystem::path> sstFiles;
                for (const auto& entry : std::filesystem::directory_iterator(root)) {
                    if (entry.path().extension() == ".sst")
                        sstFiles.push_back(entry.path());
                }
                std::sort(sstFiles.begin(), sstFiles.end());
                for (const auto& p : sstFiles) {
                    const auto fileSize = std::filesystem::file_size(p);
                    totalSstBytes += fileSize;
                    Json seg;
                    seg["file"]  = p.filename().string();
                    seg["bytes"] = fileSize;
                    // Read footer (last FOOTER_SIZE bytes)
                    std::FILE* f = std::fopen(p.string().c_str(), "rb");
                    if (f) {
                        if (std::fseek(f, -static_cast<long>(anchordb::FOOTER_SIZE), SEEK_END) == 0) {
                            anchordb::SstFooter footer;
                            // Read fields in layout order
                            std::fread(&footer.versionMajor,        1, 1, f);
                            std::fread(&footer.versionMinor,        1, 1, f);
                            std::fread(&footer.metaindexOffset,     8, 1, f);
                            std::fread(&footer.metaindexSize,       8, 1, f);
                            std::fread(&footer.indexOffset,         8, 1, f);
                            std::fread(&footer.indexSize,           8, 1, f);
                            std::fread(&footer.entryCount,          8, 1, f);
                            std::fread(&footer.tombstoneCount,      8, 1, f);
                            std::fread(&footer.createdAtUnixSeconds,8, 1, f);
                            std::fread(&footer.magic,               4, 1, f);
                            if (footer.magic == anchordb::SST_MAGIC) {
                                seg["entries"]    = footer.entryCount;
                                seg["tombstones"] = footer.tombstoneCount;
                                seg["createdAt"]  = footer.createdAtUnixSeconds;
                                seg["version"]    = std::to_string(footer.versionMajor)
                                                  + "." + std::to_string(footer.versionMinor);
                            }
                        }
                        std::fclose(f);
                    }
                    segments.push_back(seg);
                }
            }

            // Query log count
            std::size_t queryLogCount = 0;
            try {
                auto logs = store.find(Query::and_({
                    Query::gte("_id", "qlog:"),
                    Query::lt("_id",  "qlog;")
                }));
                queryLogCount = logs.size();
            } catch (...) {}

            Json result;
            result["dataDir"]       = std::filesystem::absolute(root).string();
            result["walBytes"]      = walBytes;
            result["sstBytes"]      = totalSstBytes;
            result["totalBytes"]    = walBytes + totalSstBytes;
            result["segmentCount"]  = segments.size();
            result["segments"]      = segments;
            result["queryLogCount"] = queryLogCount;
            ok(res, result);
        } catch (const std::exception& e) { serverError(res, e.what()); }
    });
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    std::string dataDir = "./anchordb_data";
    std::string host    = "0.0.0.0";
    int         port    = 7700;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--data-dir" && i + 1 < argc) dataDir = argv[++i];
        else if (arg == "--host" && i + 1 < argc) host   = argv[++i];
        else if (arg == "--port" && i + 1 < argc) port   = std::stoi(argv[++i]);
    }

    std::filesystem::create_directories(dataDir);
    const std::string absData = std::filesystem::absolute(dataDir).string();

    log("AnchorDB server");
    log("data dir : " + absData);
    log("wal file : " + absData + "/wal.log");
    log("sst dir  : " + absData + "/sst/");
    log("listen   : " + host + ":" + std::to_string(port));

    DocumentStoreConfig config;
    config.dataDir          = dataDir;
    config.segmentSizeBytes = 64 * 1024 * 1024;

    DocumentStore store(config);
    log("store ready");

    httplib::Server svr;
    registerRoutes(svr, store, dataDir);

    svr.set_exception_handler([](const httplib::Request&, httplib::Response& res,
                                  std::exception_ptr ep) {
        try { std::rethrow_exception(ep); }
        catch (const std::exception& e) { serverError(res, e.what()); }
        catch (...) { serverError(res, "unknown error"); }
    });

    log("listening");
    svr.listen(host, port);
    return EXIT_SUCCESS;
}
