#ifndef CPP_GRAPHCHI_LINALG_HPP
#define CPP_GRAPHCHI_LINALG_HPP

// Thin idiomatic-C++ analogues of the Apache Commons Math types the Java
// benchmark uses per vertex update. Backed by Eigen DYNAMIC matrices
// (heap-allocated) so each per-update construction allocates like Java's
// new BlockRealMatrix / new ArrayRealVector — the churn the study measures.
// Never switch to fixed-size Eigen types: that would stack-allocate.
#include <Eigen/Dense>

namespace cpp_graphchi {

class RealVector {
public:
    explicit RealVector(int n) : v_(Eigen::VectorXd::Zero(n)) {}
    double operator[](int i) const { return v_(i); }
    void add_to_entry(int i, double val) { v_(i) += val; }
    int size() const { return static_cast<int>(v_.size()); }
    Eigen::VectorXd& eigen() { return v_; }
    const Eigen::VectorXd& eigen() const { return v_; }
private:
    Eigen::VectorXd v_;  // dynamic → heap
};

class RealMatrix {
public:
    RealMatrix(int rows, int cols) : m_(Eigen::MatrixXd::Zero(rows, cols)) {}
    double& operator()(int i, int j) { return m_(i, j); }
    double operator()(int i, int j) const { return m_(i, j); }
    void add_to_entry(int i, int j, double val) { m_(i, j) += val; }
    int rows() const { return static_cast<int>(m_.rows()); }
    int cols() const { return static_cast<int>(m_.cols()); }
    Eigen::MatrixXd& eigen() { return m_; }
    const Eigen::MatrixXd& eigen() const { return m_; }
private:
    Eigen::MatrixXd m_;  // dynamic → heap
};

// Analogue of CholeskyDecompositionImpl: LLT of an SPD matrix.
class CholeskyDecomposition {
public:
    explicit CholeskyDecomposition(const RealMatrix& a) : llt_(a.eigen()) {}
    bool is_spd() const { return llt_.info() == Eigen::Success; }
    RealVector solve(const RealVector& b) const {
        RealVector x(b.size());
        x.eigen() = llt_.solve(b.eigen());
        return x;
    }
private:
    Eigen::LLT<Eigen::MatrixXd> llt_;
};

}  // namespace cpp_graphchi
#endif
