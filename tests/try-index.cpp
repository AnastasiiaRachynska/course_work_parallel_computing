#include <iostream>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

#include "../src/SearchSystem.h"
using namespace std;


int main() {
    SearchSystem searchSystem;
    cout << "Bucket count: " << searchSystem.invertedIndex.index.size() << endl;
    cout << "Unique terms: " << searchSystem.invertedIndex.index.size() << endl;
    
    InvertedIndex::StatsData stats = searchSystem.index_dataset(2);
    cout << "Indexed " << stats.docs_num << " documents in " << stats.build_time_ms << " ms using " << stats.threads_num << " threads." << std::endl;
    
    searchSystem.invertedIndex.index.print(cout);
    cout << "Load factor: " << searchSystem.invertedIndex.index.load_factor() << endl;
    cout << "Bucket count: " << searchSystem.invertedIndex.index.size() << endl;
    cout << "Unique terms: " << searchSystem.invertedIndex.index.size() << endl;

    return 0;
}