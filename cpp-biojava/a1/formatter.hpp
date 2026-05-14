#ifndef CPP_BIOJAVA_A1_FORMATTER_HPP
#define CPP_BIOJAVA_A1_FORMATTER_HPP

#include "properties.hpp"
#include <cstdio>

double round_half_up(double v, int decimals);
void   format_java_double(double v, char* buf /* >= 48 */);
void   format_csv_header(std::FILE* out);
void   format_csv_row(const PropertyRow& row, std::FILE* out);
void   format_progress(int n, std::FILE* out);

#endif
