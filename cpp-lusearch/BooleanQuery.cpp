#include "BooleanQuery.hpp"
#include <sstream>
#include <stdexcept>
#include <memory>
#include <utility>

namespace cpplusearch {

BooleanQuery::BooleanQuery(std::vector<lucene::BooleanClause> clauses)
    : clauses_(std::move(clauses)) {}

BooleanQuery::Builder& BooleanQuery::Builder::add(
        std::shared_ptr<lucene::Query> q, lucene::Occur occur) {
    clauses_.emplace_back(std::move(q), occur);
    return *this;
}

BooleanQuery::Builder& BooleanQuery::Builder::add(const lucene::BooleanClause& c) {
    clauses_.push_back(c);
    return *this;
}

std::shared_ptr<BooleanQuery> BooleanQuery::Builder::build() {
    return std::shared_ptr<BooleanQuery>(new BooleanQuery(std::move(clauses_)));
}

std::shared_ptr<lucene::Weight> BooleanQuery::createWeight(
        IndexSearcher&,
        lucene::ScoreMode,
        float) {
    throw std::runtime_error(
        "BooleanQuery::createWeight: not reached on DaCapo lusearch default; "
        "PORT_POLICY rule 3. If you see this, either the query unexpectedly "
        "had multiple tokens or Phase γ's minimal QueryParser is emitting "
        "BooleanQuery when it should emit a single TermQuery.");
}

std::string BooleanQuery::toString(const std::string& field) const {
    std::ostringstream oss;
    oss << "BooleanQuery(" << clauses_.size() << " clauses";
    if (!field.empty()) oss << ", field=" << field;
    oss << ")";
    return oss.str();
}

}  // namespace cpplusearch
