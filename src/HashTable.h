#ifndef COURSE_WORK_PARALLEL_COMPUTING_HASHTABLE_H
#define COURSE_WORK_PARALLEL_COMPUTING_HASHTABLE_H

#include <string>
#include <vector>
#include <mutex>
#include <ostream>
#include <atomic>
#include <shared_mutex>
using namespace std;

struct Row{
    string term;
    vector<string> doc_ids;
};

class HashTable {
private:
    vector<vector<Row>> table;
    vector<mutex> mutexes;

    mutable shared_mutex resize_mutex;
    atomic<size_t> unique_terms{0};
    atomic<bool> resize_failed{false};

    const double max_load_factor = 0.85;
    const size_t max_bucket_count = 250000;

    void rehash();

public:
    HashTable();
    void insert(const string& term, const string& doc_id);
    vector<string> find(const string& term);
    void clear();
    void print(ostream& output);

    size_t size();
    size_t bucket_count();
    double load_factor();
    bool has_resize_error();
};

#endif