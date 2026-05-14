#ifndef CPP_BIOJAVA_A3_FORMATTER_HPP
#define CPP_BIOJAVA_A3_FORMATTER_HPP

#include "IPeptideProperties.hpp"
#include "ProteinSequence.hpp"
#include <cstdio>
#include <string>

double round_half_up(double v, int decimals);
void   format_java_double(double v, char* buf /* >= 48 */);
void   format_csv_header(std::FILE* out);
void   format_csv_row(const std::string& name,
                      const IPeptideProperties& props,
                      const ProteinSequencePtr& seq,
                      std::FILE* out);
void   format_progress(int n, std::FILE* out);

#endif
