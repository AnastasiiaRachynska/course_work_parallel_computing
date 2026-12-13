#include "HashTable.h"
#include <new>

HashTable::HashTable(): table(16384), mutexes(128) {}

void HashTable::clear() {
    unique_lock<shared_mutex> resize_lock(resize_mutex);

    for (auto& bucket : table) bucket.clear();

    unique_terms = 0;
    resize_failed = false;
}


void HashTable::insert(const string& term, const string& doc_id){
    bool needs_rehash = false;

    {
        shared_lock<shared_mutex> resize_lock(resize_mutex);
        
        hash<string> hasher;
        size_t bucket_index = hasher(term) % table.size();
        size_t mutex_index = bucket_index % mutexes.size();

        lock_guard<mutex> lock(mutexes[mutex_index]);
        for (Row& raw : table[bucket_index]) {
            if (raw.term == term) {
                raw.doc_ids.push_back(doc_id);
                return;
            }
        }

        table[bucket_index].push_back({term, {doc_id}});
        unique_terms++;    
        if (static_cast<double>(unique_terms.load()) / table.size() > max_load_factor)
            needs_rehash = true;
    }
    if (needs_rehash) rehash();
}


vector<string> HashTable::find(const string& term) {
    shared_lock<shared_mutex> resize_lock(resize_mutex);

    hash<string> hasher;
    size_t bucket_index = hasher(term) % table.size();
    size_t mutex_index = bucket_index % mutexes.size();
    
    lock_guard<mutex> lock(mutexes[mutex_index]);

    for (const Row& row : table[bucket_index])
        if (row.term == term) return row.doc_ids;

    return {};
}

void HashTable::print(ostream& output) {
    shared_lock<shared_mutex> resize_lock(resize_mutex);

    for (size_t i = 0; i < table.size(); i++) {
        lock_guard<mutex> lock(mutexes[i % mutexes.size()]);

        for (const Row& row : table[i]) {
            output << row.term << ": ";
            for (const string& doc_id : row.doc_ids)
                output << doc_id << " ";
            output << endl;
        }
    }
}

double HashTable::load_factor() {
    shared_lock<shared_mutex> resize_lock(resize_mutex);
    if (table.empty()) return 0.0;
    return static_cast<double>(unique_terms.load()) / table.size();
}

size_t HashTable::bucket_count() {
    shared_lock<shared_mutex> resize_lock(resize_mutex);
    return table.size();
}

void HashTable::rehash() {
    unique_lock<shared_mutex> resize_lock(resize_mutex);

    while (static_cast<double>(unique_terms.load()) / table.size() > max_load_factor) {
        if (table.size() >= max_bucket_count) {
            resize_failed.store(true);
            return;
        }

        size_t new_size = table.size() * 2;
        if (new_size > max_bucket_count) new_size = max_bucket_count;

        try {
            vector<vector<Row>> new_table(new_size);
            hash<string> hasher;

            for (const vector<Row>& bucket : table) {
                for (const Row& row : bucket) {
                    size_t bucket_index = hasher(row.term) % new_table.size();
                    new_table[bucket_index].push_back(row);
                }
            }

            table.swap(new_table);
        } catch (const bad_alloc&) {
            resize_failed = true;
            return;
        }
    }
}

size_t HashTable::size() {
    return unique_terms.load();
}

bool HashTable::has_resize_error() {
    return resize_failed.load();
}