#include <iostream>
#include <fstream>
#include <string>
#include <unordered_map>
#include <queue>
#include <stack>
#include <limits>

using namespace std;

struct Item {
    int id;
    string name;
    string category;
    string location;
    string dateStr;
    string reporterName;
    string status; // "Lost", "Found", "Claimed"
    string claimedBy;
    Item* next;

    Item(int _id, string _name, string _cat, string _loc, string _date, string _rep, string _st)
        : id(_id), name(_name), category(_cat), location(_loc),
          dateStr(_date), reporterName(_rep), status(_st), claimedBy(""), next(nullptr) {}
};

struct ClaimRequest {
    int itemId;
    string studentName;
    string rollNo;
};

class LostAndFoundSystem {
private:
    Item* head;
    unordered_map<int, Item*> itemMap;
    queue<ClaimRequest> claimQueue;
    stack<int> actionHistory;
    int nextId;

    string escapeJson(const string& s) {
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

public:
    LostAndFoundSystem() : head(nullptr), nextId(101) {
        exportToJson();
    }

    ~LostAndFoundSystem() {
        Item* curr = head;
        while (curr != nullptr) {
            Item* temp = curr->next;
            delete curr;
            curr = temp;
        }
    }

    void addItem(const string& status) {
        string name, category, location, dateStr, reporter;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        cout << "Enter Item Name: ";
        getline(cin, name);
        cout << "Enter Category (ID Card / Books / Electronics / Keys / Other): ";
        getline(cin, category);
        cout << "Enter Location (e.g., Library, Lab 2, Canteen): ";
        getline(cin, location);
        cout << "Enter Date (e.g., 27-11-2026): ";
        getline(cin, dateStr);
        cout << "Enter Student/Reporter Name: ";
        getline(cin, reporter);

        int id = nextId++;
        Item* newItem = new Item(id, name, category, location, dateStr, reporter, status);
        newItem->next = head;
        head = newItem;

        itemMap[id] = newItem;
        actionHistory.push(id);

        cout << "[" << status << "] Item added with ID: " << id << "\n";
        exportToJson();
    }

    void searchById() {
        int id;
        cout << "Enter Item ID to search: ";
        cin >> id;

        auto it = itemMap.find(id);
        if (it == itemMap.end() || it->second == nullptr) {
            cout << "Item with ID " << id << " not found.\n";
            return;
        }

        Item* item = it->second;
        cout << "\n--- Item Details ---\n";
        cout << "ID: " << item->id << "\n";
        cout << "Name: " << item->name << "\n";
        cout << "Category: " << item->category << "\n";
        cout << "Location: " << item->location << "\n";
        cout << "Date: " << item->dateStr << "\n";
        cout << "Reported By: " << item->reporterName << "\n";
        cout << "Status: " << item->status << "\n";
        if (item->status == "Claimed") {
            cout << "Claimed By: " << item->claimedBy << "\n";
        }
        cout << "--------------------\n";
    }

    void requestClaim() {
        int id;
        string studentName, rollNo;
        cout << "Enter Item ID to claim: ";
        cin >> id;

        if (itemMap.find(id) == itemMap.end() || itemMap[id] == nullptr) {
            cout << "Invalid Item ID.\n";
            return;
        }

        if (itemMap[id]->status == "Claimed") {
            cout << "This item is already claimed.\n";
            return;
        }

        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << "Enter Your Name: ";
        getline(cin, studentName);
        cout << "Enter Roll No / PRN: ";
        getline(cin, rollNo);

        claimQueue.push({id, studentName, rollNo});
        cout << "Claim request queued for Item ID " << id << " (Queue size: " << claimQueue.size() << ").\n";
        exportToJson();
    }

    void processNextClaim() {
        if (claimQueue.empty()) {
            cout << "No pending claim requests in queue.\n";
            return;
        }

        ClaimRequest req = claimQueue.front();
        claimQueue.pop();

        auto it = itemMap.find(req.itemId);
        if (it != itemMap.end() && it->second != nullptr) {
            if (it->second->status != "Claimed") {
                it->second->status = "Claimed";
                it->second->claimedBy = req.studentName + " (" + req.rollNo + ")";
                cout << "Approved claim for Item ID " << req.itemId << " by " << it->second->claimedBy << ".\n";
            } else {
                cout << "Item ID " << req.itemId << " was already claimed.\n";
            }
        }
        exportToJson();
    }

    void undoLastAdd() {
        if (actionHistory.empty()) {
            cout << "Nothing to undo.\n";
            return;
        }

        int targetId = actionHistory.top();
        actionHistory.pop();

        Item* curr = head;
        Item* prev = nullptr;
        while (curr != nullptr) {
            if (curr->id == targetId) {
                if (prev == nullptr) head = curr->next;
                else prev->next = curr->next;

                itemMap.erase(targetId);
                cout << "Undid last added item: [" << curr->id << "] " << curr->name << "\n";
                delete curr;
                exportToJson();
                return;
            }
            prev = curr;
            curr = curr->next;
        }
        cout << "Last item already removed.\n";
    }

    void displayAll() {
        if (head == nullptr) {
            cout << "No items recorded yet.\n";
            return;
        }

        cout << "\nID   | Status  | Name                 | Category     | Location\n";
        cout << "---------------------------------------------------------------------\n";
        Item* curr = head;
        while (curr != nullptr) {
            cout << curr->id << "  | "
                 << curr->status << "    | "
                 << curr->name << " | "
                 << curr->category << " | "
                 << curr->location << "\n";
            curr = curr->next;
        }
    }

    void exportToJson() {
        ofstream out("lost_found_state.json", ios::out | ios::trunc);
        if (!out.is_open()) return;

        int totalCount = 0, lostCount = 0, foundCount = 0, claimedCount = 0;
        Item* curr = head;
        while (curr != nullptr) {
            totalCount++;
            if (curr->status == "Lost") lostCount++;
            else if (curr->status == "Found") foundCount++;
            else if (curr->status == "Claimed") claimedCount++;
            curr = curr->next;
        }

        out << "{\n";
        out << "  \"summary\": {\n";
        out << "    \"total\": " << totalCount << ",\n";
        out << "    \"lost\": " << lostCount << ",\n";
        out << "    \"found\": " << foundCount << ",\n";
        out << "    \"claimed\": " << claimedCount << ",\n";
        out << "    \"pendingClaims\": " << claimQueue.size() << "\n";
        out << "  },\n";

        out << "  \"items\": [\n";
        curr = head;
        bool first = true;
        while (curr != nullptr) {
            if (!first) out << ",\n";
            first = false;
            out << "    {\n";
            out << "      \"id\": " << curr->id << ",\n";
            out << "      \"name\": \"" << escapeJson(curr->name) << "\",\n";
            out << "      \"category\": \"" << escapeJson(curr->category) << "\",\n";
            out << "      \"location\": \"" << escapeJson(curr->location) << "\",\n";
            out << "      \"date\": \"" << escapeJson(curr->dateStr) << "\",\n";
            out << "      \"reporter\": \"" << escapeJson(curr->reporterName) << "\",\n";
            out << "      \"status\": \"" << escapeJson(curr->status) << "\",\n";
            out << "      \"claimedBy\": \"" << escapeJson(curr->claimedBy) << "\"\n";
            out << "    }";
            curr = curr->next;
        }
        out << "\n  ],\n";

        out << "  \"claimQueue\": [\n";
        queue<ClaimRequest> qCopy = claimQueue;
        bool firstQ = true;
        while (!qCopy.empty()) {
            ClaimRequest r = qCopy.front();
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
};

int main() {
    LostAndFoundSystem sys;
    int choice;

    while (true) {
        cout << "\n=== Student Item Lost & Found System ===\n";
        cout << "1. Report Lost Item\n";
        cout << "2. Report Found Item\n";
        cout << "3. Search Item by ID\n";
        cout << "4. Request Item Claim (Add to Queue)\n";
        cout << "5. Process Next Claim (FIFO)\n";
        cout << "6. Display All Items\n";
        cout << "7. Undo Last Added Item\n";
        cout << "0. Exit\n";
        cout << "Enter choice: ";

        if (!(cin >> choice)) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Invalid input. Please enter a number.\n";
            continue;
        }

        switch (choice) {
            case 1: sys.addItem("Lost"); break;
            case 2: sys.addItem("Found"); break;
            case 3: sys.searchById(); break;
            case 4: sys.requestClaim(); break;
            case 5: sys.processNextClaim(); break;
            case 6: sys.displayAll(); break;
            case 7: sys.undoLastAdd(); break;
            case 0:
                cout << "Exiting...\n";
                return 0;
            default:
                cout << "Invalid option.\n";
        }
    }
}