#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <queue>
#include <stack>
#include <limits>
#include <cctype>

using namespace std;

struct Item {
    int id;
    string name;
    string category;
    string location;
    string dateStr;
    string reporter;
    string status; // "Lost", "Found", "Claimed"
    string claimedBy;
    Item* next;

    Item(int _id, string _name, string _cat, string _loc,
         string _date, string _rep, string _st, string _claimed)
        : id(_id), name(_name), category(_cat), location(_loc),
          dateStr(_date), reporter(_rep), status(_st),
          claimedBy(_claimed), next(nullptr) {}
};

struct ClaimReq {
    int itemId;
    string studentName;
    string rollNo;
};

struct UndoEntry {
    string type; // "ADD" or "CLAIM"
    int itemId;
    string prevStatus;
    string prevClaimedBy;
    ClaimReq claimData;
};

class DSManager {
private:
    Item* head;
    unordered_map<int, Item*> hashTable; // Fast lookup by Item ID
    queue<ClaimReq> claimQueue;          // FIFO queue for claim requests
    stack<UndoEntry> undoStack;          // LIFO stack for undo operations
    int nextId;
    const string stateFile = "lost_found_state.json";

    static string escapeJson(const string& s) {
        string out;
        for (char c : s) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else out += c;
        }
        return out;
    }

    static string toLowerStr(const string& s) {
        string out = s;
        for (char& c : out) {
            c = (char)tolower((unsigned char)c);
        }
        return out;
    }

    static string extractString(const string& obj, const string& key) {
        string pat = "\"" + key + "\"";
        size_t p = obj.find(pat);
        if (p == string::npos) return "";
        size_t colon = obj.find(':', p + pat.size());
        if (colon == string::npos) return "";
        size_t q1 = obj.find('"', colon + 1);
        if (q1 == string::npos) return "";

        string val;
        bool esc = false;
        for (size_t i = q1 + 1; i < obj.size(); ++i) {
            char c = obj[i];
            if (esc) {
                if (c == 'n') val += '\n';
                else if (c == 'r') val += '\r';
                else if (c == 't') val += '\t';
                else val += c;
                esc = false;
            } else if (c == '\\') {
                esc = true;
            } else if (c == '"') {
                break;
            } else {
                val += c;
            }
        }
        return val;
    }

    static int extractInt(const string& obj, const string& key, int fallback = 0) {
        string pat = "\"" + key + "\"";
        size_t p = obj.find(pat);
        if (p == string::npos) return fallback;
        size_t colon = obj.find(':', p + pat.size());
        if (colon == string::npos) return fallback;

        size_t i = colon + 1;
        while (i < obj.size() && (obj[i] == ' ' || obj[i] == '\n' || obj[i] == '\r' || obj[i] == '\t')) {
            ++i;
        }

        string numStr;
        while (i < obj.size() && (isdigit((unsigned char)obj[i]) || obj[i] == '-')) {
            numStr += obj[i++];
        }
        if (numStr.empty()) return fallback;

        try {
            return stoi(numStr);
        } catch (...) {
            return fallback;
        }
    }

    static vector<string> splitObjects(const string& arrContent) {
        vector<string> objs;
        int depth = 0;
        bool inStr = false;
        bool esc = false;
        size_t start = string::npos;

        for (size_t i = 0; i < arrContent.size(); ++i) {
            char c = arrContent[i];
            if (inStr) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') {
                inStr = true;
            } else if (c == '{') {
                if (depth == 0) start = i;
                depth++;
            } else if (c == '}') {
                depth--;
                if (depth == 0 && start != string::npos) {
                    objs.push_back(arrContent.substr(start, i - start + 1));
                    start = string::npos;
                }
            }
        }
        return objs;
    }

    static string extractArrayBody(const string& json, const string& key) {
        string pat = "\"" + key + "\"";
        size_t p = json.find(pat);
        if (p == string::npos) return "";
        size_t br1 = json.find('[', p + pat.size());
        if (br1 == string::npos) return "";

        int depth = 0;
        bool inStr = false;
        bool esc = false;
        for (size_t i = br1; i < json.size(); ++i) {
            char c = json[i];
            if (inStr) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') {
                inStr = true;
            } else if (c == '[') {
                depth++;
            } else if (c == ']') {
                depth--;
                if (depth == 0) {
                    return json.substr(br1 + 1, i - br1 - 1);
                }
            }
        }
        return "";
    }

    int calcMatchScore(Item* a, Item* b) {
        if (!a || !b || a->status == b->status) return 0;
        if (a->status == "Claimed" || b->status == "Claimed") return 0;

        int score = 0;
        string nameA = toLowerStr(a->name);
        string nameB = toLowerStr(b->name);
        string locA = toLowerStr(a->location);
        string locB = toLowerStr(b->location);
        string catA = toLowerStr(a->category);
        string catB = toLowerStr(b->category);

        if (!nameA.empty() && !nameB.empty()) {
            if (nameA == nameB) score += 50;
            else if (nameA.find(nameB) != string::npos || nameB.find(nameA) != string::npos) score += 35;
        }

        if (!locA.empty() && !locB.empty()) {
            if (locA == locB) score += 30;
            else if (locA.find(locB) != string::npos || locB.find(locA) != string::npos) score += 20;
        }

        if (!catA.empty() && !catB.empty() && catA == catB) {
            score += 20;
        }

        return score;
    }

    void clearStructures() {
        Item* curr = head;
        while (curr) {
            Item* nxt = curr->next;
            delete curr;
            curr = nxt;
        }
        head = nullptr;
        hashTable.clear();
        while (!claimQueue.empty()) claimQueue.pop();
        while (!undoStack.empty()) undoStack.pop();
    }

public:
    DSManager() : head(nullptr), nextId(101) {
        loadFromJson();
    }

    ~DSManager() {
        clearStructures();
    }

    void loadFromJson() {
        clearStructures();
        ifstream in(stateFile);
        if (!in.is_open()) {
            nextId = 101;
            saveToJson();
            return;
        }

        ostringstream ss;
        ss << in.rdbuf();
        string content = ss.str();
        if (content.empty()) {
            nextId = 101;
            saveToJson();
            return;
        }

        nextId = extractInt(content, "nextId", 101);

        string itemsBody = extractArrayBody(content, "items");
        vector<string> itemObjs = splitObjects(itemsBody);
        for (int i = (int)itemObjs.size() - 1; i >= 0; --i) {
            const string& o = itemObjs[i];
            int id = extractInt(o, "id", 0);
            if (id <= 0) continue;

            Item* node = new Item(
                id,
                extractString(o, "name"),
                extractString(o, "category"),
                extractString(o, "location"),
                extractString(o, "date"),
                extractString(o, "reporter"),
                extractString(o, "status"),
                extractString(o, "claimedBy")
            );
            node->next = head;
            head = node;
            hashTable[id] = node;
            if (id >= nextId) nextId = id + 1;
        }

        string queueBody = extractArrayBody(content, "claimQueue");
        vector<string> qObjs = splitObjects(queueBody);
        for (const string& qo : qObjs) {
            ClaimReq req{
                extractInt(qo, "itemId", 0),
                extractString(qo, "studentName"),
                extractString(qo, "rollNo")
            };
            if (req.itemId > 0) {
                claimQueue.push(req);
            }
        }
    }

    void saveToJson() {
        ofstream out(stateFile, ios::out | ios::trunc);
        if (!out.is_open()) return;

        out << "{\n";
        out << "  \"nextId\": " << nextId << ",\n";
        out << "  \"items\": [\n";

        Item* curr = head;
        bool first = true;
        while (curr) {
            if (!first) out << ",\n";
            first = false;
            out << "    {\n";
            out << "      \"id\": " << curr->id << ",\n";
            out << "      \"name\": \"" << escapeJson(curr->name) << "\",\n";
            out << "      \"category\": \"" << escapeJson(curr->category) << "\",\n";
            out << "      \"location\": \"" << escapeJson(curr->location) << "\",\n";
            out << "      \"date\": \"" << escapeJson(curr->dateStr) << "\",\n";
            out << "      \"reporter\": \"" << escapeJson(curr->reporter) << "\",\n";
            out << "      \"status\": \"" << escapeJson(curr->status) << "\",\n";
            out << "      \"claimedBy\": \"" << escapeJson(curr->claimedBy) << "\"\n";
            out << "    }";
            curr = curr->next;
        }
        out << "\n  ],\n";

        out << "  \"claimQueue\": [\n";
        queue<ClaimReq> qCopy = claimQueue;
        bool firstQ = true;
        while (!qCopy.empty()) {
            ClaimReq r = qCopy.front();
            qCopy.pop();
            if (!firstQ) out << ",\n";
            firstQ = false;
            out << "    {\"itemId\": " << r.itemId
                << ", \"studentName\": \"" << escapeJson(r.studentName)
                << "\", \"rollNo\": \"" << escapeJson(r.rollNo) << "\"}";
        }
        out << "\n  ]\n";
        out << "}\n";
        out.close();
    }

    void printLinkedList() {
        loadFromJson();
        cout << "\n--- Linked List Traversal ---\n";
        int count = 0;
        Item* curr = head;
        while (curr) {
            count++;
            cout << "[" << count << "] #" << curr->id << " | " << curr->name
                 << " (" << curr->status << ") @ " << curr->location << "\n";
            curr = curr->next;
        }
        if (count == 0) cout << "(Empty Linked List)\n";
        cout << "Pending Claims in Queue: " << claimQueue.size() << "\n";
    }

    void searchItemHash() {
        loadFromJson();
        int id;
        cout << "Enter Item ID (Hash Table Lookup): ";
        if (!(cin >> id)) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Invalid ID.\n";
            return;
        }

        auto it = hashTable.find(id);
        if (it == hashTable.end() || !it->second) {
            cout << "Item #" << id << " not found in Hash Table.\n";
            return;
        }

        Item* item = it->second;
        cout << "\n[Found via Hash Table]\n";
        cout << "ID: #" << item->id
             << " | Name: " << item->name
             << " | Category: " << item->category
             << " | Status: " << item->status
             << " | Location: " << item->location << "\n";
        if (!item->claimedBy.empty()) {
            cout << "Claimed By: " << item->claimedBy << "\n";
        }
    }

    void processNextClaimFIFO() {
        loadFromJson();
        if (claimQueue.empty()) {
            cout << "Claim Queue is empty.\n";
            return;
        }

        ClaimReq req = claimQueue.front();
        claimQueue.pop();

        auto it = hashTable.find(req.itemId);
        if (it != hashTable.end() && it->second) {
            Item* item = it->second;
            UndoEntry u{"CLAIM", item->id, item->status, item->claimedBy, req};
            undoStack.push(u);

            item->status = "Claimed";
            item->claimedBy = req.studentName + " (" + req.rollNo + ")";
            cout << "Claim approved for Item #" << item->id << " -> " << item->claimedBy << "\n";
        } else {
            cout << "Queued Item #" << req.itemId << " not found; removed from queue.\n";
        }
        saveToJson();
    }

    void undoLastAction() {
        loadFromJson();
        if (undoStack.empty()) {
            cout << "No C++ stack claim action to undo.\n";
            return;
        }

        UndoEntry u = undoStack.top();
        undoStack.pop();

        if (u.type == "CLAIM") {
            auto it = hashTable.find(u.itemId);
            if (it != hashTable.end() && it->second) {
                it->second->status = u.prevStatus;
                it->second->claimedBy = u.prevClaimedBy;
                claimQueue.push(u.claimData);
                cout << "Undid claim for Item #" << u.itemId << ".\n";
            }
        }
        saveToJson();
    }

    void findPossibleMatches() {
        loadFromJson();
        cout << "\n--- Possible Lost & Found Matches ---\n";
        bool foundAny = false;

        for (Item* outer = head; outer != nullptr; outer = outer->next) {
            if (outer->status != "Lost") continue;
            for (Item* inner = head; inner != nullptr; inner = inner->next) {
                if (inner->status != "Found") continue;

                int score = calcMatchScore(outer, inner);
                if (score >= 40) {
                    foundAny = true;
                    Item* lostNode = hashTable[outer->id];
                    Item* foundNode = hashTable[inner->id];
                    cout << "[Match Score: " << score << "%] "
                         << "LOST #" << lostNode->id << " (" << lostNode->name << " @ " << lostNode->location << ")"
                         << "  <--->  "
                         << "FOUND #" << foundNode->id << " (" << foundNode->name << " @ " << foundNode->location << ")\n";
                }
            }
        }

        if (!foundAny) {
            cout << "No strong matches found yet.\n";
        }
    }
};

int main() {
    DSManager ds;
    int choice;

    while (true) {
        cout << "\n=== C++ Data Structures Engine (Synced with lost_found_state.json) ===\n";
        cout << "1. Reload & Display Linked List\n";
        cout << "2. Search Item by ID (Hash Table)\n";
        cout << "3. Process Next Claim Request (FIFO Queue)\n";
        cout << "4. Undo Last Claim Action (Stack)\n";
        cout << "5. Find Possible Lost & Found Matches\n";
        cout << "0. Exit\n";
        cout << "Choice: ";

        if (!(cin >> choice)) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            continue;
        }

        switch (choice) {
            case 1: ds.printLinkedList(); break;
            case 2: ds.searchItemHash(); break;
            case 3: ds.processNextClaimFIFO(); break;
            case 4: ds.undoLastAction(); break;
            case 5: ds.findPossibleMatches(); break;
            case 0: return 0;
            default: cout << "Invalid choice.\n";
        }
    }
}
