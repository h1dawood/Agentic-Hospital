//COPY RIGHT TO ECU ONLY ONE TEAM

// ============================================================
//  Login accounts:
//    Admin   : admin              / admin123
//    Doctor  : alice@hospital.com / doctor123
//    Patient : john@email.com     / patient123
// ============================================================

// This line must come BEFORE all includes on Windows
// It stops annoying "unsafe function" warnings from Microsoft compiler
#define _CRT_SECURE_NO_WARNINGS

// This stops Windows from defining its own min/max which clash with C++ ones
#define NOMINMAX

// ── Standard C++ libraries we use ───────────────────────────
#include <iostream>   // cout, cin
#include <fstream>    // reading/writing files
#include <sstream>    // ostringstream, istringstream (string building)
#include <vector>     // dynamic arrays (vector<Patient>, etc.)
#include <string>     // std::string
#include <algorithm>  // transform (for lowercase), remove, replace
#include <stdexcept>  // std::exception
#include <iomanip>    // setw, setfill, fixed, setprecision (formatting output)
#include <map>        // not heavily used but included for future use
#include <limits>     // numeric_limits (for cin.ignore)
#include <cmath>      // abs()
#include <ctime>      // time(), localtime (for current date)
#include <cctype>     // isspace(), toupper(), tolower()
#include <cstdlib>    // system() for Windows console setup

// ── External libraries ───────────────────────────────────────
#include <curl/curl.h>       // HTTP requests to the Python AI backend
#include <nlohmann/json.hpp> // Easy JSON building and parsing

// These lines let us write  json  instead of  nlohmann::json
// and write  cout  instead of  std::cout
using json = nlohmann::json;
using namespace std;

// ── The address of our Python AI backend ────────────────────
// If you move the backend to a different machine, change this one line
static const string BACKEND_URL = "http://127.0.0.1:5000/chat";

// ============================================================
//  COLOUR HELPERS
//  These are special codes that change text colour in the terminal.
//  They work on Linux/macOS and on Windows 10+ (after activation in main).
//  Usage:  cout << Color::GREEN << "hello" << Color::RESET;
// ============================================================
namespace Color {
    const string RESET = "\033[0m";   // back to normal colour
    const string BOLD = "\033[1m";   // bold text
    const string RED = "\033[31m";  // red   (errors)
    const string GREEN = "\033[32m";  // green (success)
    const string YELLOW = "\033[33m";  // yellow (warnings)
    const string CYAN = "\033[36m";  // cyan  (headers)
    const string WHITE = "\033[97m";  // bright white
}

// ============================================================
//  CURL WRITE CALLBACK
//  libcurl calls this function every time a chunk of data arrives
//  from the server. We simply append it to our result string.
//  'userp' is a pointer to our string buffer.
// ============================================================
static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    // Cast the void pointer back to a string pointer, then append data
    string* buffer = (string*)userp;
    buffer->append((char*)contents, size * nmemb);
    return size * nmemb;
}

// ============================================================
//  DATE AND TIME
//  We store dates as five simple integers.
//  Example: 15th June 2025 at 9:00 → day=15, month=6, year=2025, hour=9, minute=0
// ============================================================
struct DateTime {

    // The five parts of a date/time
    int day;
    int month;
    int year;
    int hour;
    int minute;

    // Default constructor: sets to 01/01/2024 00:00
    DateTime() {
        day = 1;
        month = 1;
        year = 2024;
        hour = 0;
        minute = 0;
    }

    // Constructor that accepts all five values
    DateTime(int d, int m, int y, int h, int mi) {
        day = d;
        month = m;
        year = y;
        hour = h;
        minute = mi;
    }

    // Compare two DateTimes so we can sort them (earliest first)
    bool operator<(const DateTime& other) const {
        if (year != other.year)   return year < other.year;
        if (month != other.month)  return month < other.month;
        if (day != other.day)    return day < other.day;
        if (hour != other.hour)   return hour < other.hour;
        return minute < other.minute;
    }

    // Returns true if two appointment times are within 30 minutes of each other
    // (used to detect scheduling conflicts)
    bool overlapsWith(const DateTime& other) const {
        // Convert both dates to a single "total minutes" number
        // so we can compare them with simple subtraction
        long long myMinutes = ((long long)(year * 12 + month) * 31 + day) * 1440 + hour * 60 + minute;
        long long otherMinutes = ((long long)(other.year * 12 + other.month) * 31 + other.day) * 1440 + other.hour * 60 + other.minute;

        // If the difference is less than 30 minutes → conflict
        long long difference = myMinutes - otherMinutes;
        if (difference < 0) difference = -difference; // absolute value
        return difference < 30;
    }

    // Returns a nicely formatted string like "15/06/2025 09:00"
    string toString() const {
        ostringstream result;
        result << setw(2) << setfill('0') << day << "/"
            << setw(2) << setfill('0') << month << "/" << year << " "
            << setw(2) << setfill('0') << hour << ":"
            << setw(2) << setfill('0') << minute;
        return result.str();
    }

    // Converts to a compact string for saving to file: "15,6,2025,9,0"
    string serialize() const {
        return to_string(day) + "," + to_string(month) + "," +
            to_string(year) + "," + to_string(hour) + "," + to_string(minute);
    }

    // Reads a saved string "15,6,2025,9,0" and creates a DateTime from it
    static DateTime deserialize(const string& savedString) {
        istringstream stream(savedString);
        string token;
        int parts[5] = { 0, 0, 0, 0, 0 };
        int index = 0;
        // Split by commas
        while (getline(stream, token, ',') && index < 5) {
            parts[index] = stoi(token);
            index++;
        }
        return DateTime(parts[0], parts[1], parts[2], parts[3], parts[4]);
    }
};

// ============================================================
//  CUSTOM ERROR CLASSES
//  Instead of just crashing, we throw specific error types
//  so the calling code can handle each case differently.
//
//  All errors inherit from HospitalException.
//  HospitalException inherits from std::exception (built-in).
// ============================================================

// Base error class — all hospital errors extend this
class HospitalException : public exception {
    string errorMessage;
public:
    explicit HospitalException(const string& message) : errorMessage(message) {}
    // what() is the standard method to get the error message text
    const char* what() const noexcept override { return errorMessage.c_str(); }
};

// Thrown when two appointments clash in time
class ScheduleConflictException : public HospitalException {
public:
    explicit ScheduleConflictException(const string& message)
        : HospitalException("Schedule Conflict: " + message) {
    }
};

// Thrown when we look for something that doesn't exist
class NotFoundException : public HospitalException {
public:
    explicit NotFoundException(const string& message)
        : HospitalException("Not Found: " + message) {
    }
};

// Thrown when input data fails validation (empty name, negative fee, etc.)
class InvalidDataException : public HospitalException {
public:
    explicit InvalidDataException(const string& message)
        : HospitalException("Invalid Data: " + message) {
    }
};

// ============================================================
//  BASE CLASS: Person
//  Both Doctor and Patient share these basic fields.
//  'protected' means subclasses (Doctor, Patient) can access them directly.
// ============================================================
class Person {
protected:
    int    id;
    int    age;
    string name;
    string phone;
    string email;

public:
    // Default constructor — sets id and age to 0, strings are empty
    Person() {
        id = 0;
        age = 0;
    }

    // Main constructor — validates name and age
    Person(int personId, const string& personName, int personAge,
        const string& personPhone, const string& personEmail) {
        // Validate the data before storing it
        if (personName.empty())
            throw InvalidDataException("Name cannot be empty.");
        if (personAge <= 0 || personAge > 150)
            throw InvalidDataException("Age must be between 1 and 150.");

        id = personId;
        name = personName;
        age = personAge;
        phone = personPhone;
        email = personEmail;
    }

    // Virtual destructor — required when using inheritance with pointers
    virtual ~Person() {}

    // ── Getters (read-only access) ──────────────────────────
    int    getId()    const { return id; }
    string getName()  const { return name; }
    int    getAge()   const { return age; }
    string getPhone() const { return phone; }
    string getEmail() const { return email; }

    // ── Setters (allow updating) ────────────────────────────
    void setPhone(const string& newPhone) { phone = newPhone; }
    void setEmail(const string& newEmail) { email = newEmail; }

    // Print this person's basic info on one line
    // 'virtual' allows Doctor and Patient to override this with extra info
    virtual void display() const {
        cout << "ID:" << id << " | " << name
            << " | Age:" << age << " | " << phone << " | " << email;
    }

    // Returns the role name as text (overridden in subclasses)
    virtual string getRole() const { return "Person"; }

    // Convert to a string for saving to file: "id|name|age|phone|email"
    virtual string serialize() const {
        return to_string(id) + "|" + name + "|" + to_string(age) + "|" + phone + "|" + email;
    }
};

// ============================================================
//  DEPARTMENT
//  Represents a hospital department like "Cardiology" or "General".
//  Doctors are assigned to departments by departmentId.
// ============================================================
class Department {
    int    id;
    string name;
    string location;

public:
    // Default constructor
    Department() { id = 0; }

    // Main constructor
    Department(int deptId, const string& deptName, const string& deptLocation) {
        id = deptId;
        name = deptName;
        location = deptLocation;
    }

    // Getters
    int    getId()       const { return id; }
    string getName()     const { return name; }
    string getLocation() const { return location; }

    // Print department info
    void display() const {
        cout << "  Dept #" << id << " | " << name << " @ " << location << "\n";
    }

    // Save to file as "id|name|location"
    string serialize() const {
        return to_string(id) + "|" + name + "|" + location;
    }

    // Read from a saved line "id|name|location" and rebuild the Department
    static Department deserialize(const string& line) {
        istringstream stream(line);
        string token;
        vector<string> parts;

        // Split by '|'
        while (getline(stream, token, '|')) {
            parts.push_back(token);
        }

        if (parts.size() < 3)
            throw InvalidDataException("Bad department record in file.");

        return Department(stoi(parts[0]), parts[1], parts[2]);
    }
};

// ============================================================
//  DOCTOR  (extends Person)
//  A Doctor is a Person with extra medical fields.
// ============================================================
class Doctor : public Person {
    string specialization; // e.g. "Cardiologist"
    int    departmentId;   // which department this doctor belongs to
    double consultationFee; // fee per visit in dollars

public:
    // Default constructor
    Doctor() : Person() {
        departmentId = 0;
        consultationFee = 0.0;
    }

    // Main constructor
    Doctor(int personId, const string& personName, int personAge,
        const string& personPhone, const string& personEmail,
        const string& spec, int deptId, double fee)
        : Person(personId, personName, personAge, personPhone, personEmail)
    {
        if (fee < 0)
            throw InvalidDataException("Consultation fee cannot be negative.");

        specialization = spec;
        departmentId = deptId;
        consultationFee = fee;
    }

    // Getters
    string getSpecialization() const { return specialization; }
    int    getDepartmentId()   const { return departmentId; }
    double getFee()            const { return consultationFee; }

    // Update the fee (with validation)
    void setFee(double newFee) {
        if (newFee < 0)
            throw InvalidDataException("Fee cannot be negative.");
        consultationFee = newFee;
    }

    string getRole() const override { return "Doctor"; }

    // Print doctor info (calls Person::display() first, then adds extra fields)
    void display() const override {
        Person::display();
        cout << " | " << specialization
            << " | Dept:" << departmentId
            << " | $" << fixed << setprecision(2) << consultationFee;
    }

    // Save to file: "DOCTOR|id|name|age|phone|email|spec|deptId|fee"
    string serialize() const override {
        return "DOCTOR|" + Person::serialize() + "|" + specialization + "|" +
            to_string(departmentId) + "|" + to_string(consultationFee);
    }

    // Read from saved line and rebuild Doctor
    static Doctor deserialize(const string& line) {
        istringstream stream(line);
        string token;
        vector<string> parts;

        while (getline(stream, token, '|')) {
            parts.push_back(token);
        }

        if (parts.size() < 9)
            throw InvalidDataException("Bad doctor record in file.");

        // parts[0]="DOCTOR", [1]=id, [2]=name, [3]=age, [4]=phone,
        // [5]=email, [6]=spec, [7]=deptId, [8]=fee
        return Doctor(stoi(parts[1]), parts[2], stoi(parts[3]),
            parts[4], parts[5], parts[6],
            stoi(parts[7]), stod(parts[8]));
    }
};

// ============================================================
//  MEDICAL RECORD
//  One medical record = one visit between a patient and doctor.
//  Stored in two places: Hospital's master list AND patient's history.
// ============================================================
class MedicalRecord {
    int      recordId;
    int      patientId;
    int      doctorId;
    DateTime date;
    string   diagnosis;
    string   prescription;
    string   notes;

public:
    // Default constructor
    MedicalRecord() {
        recordId = 0;
        patientId = 0;
        doctorId = 0;
    }

    // Main constructor
    MedicalRecord(int recId, int patId, int docId, const DateTime& visitDate,
        const string& diag, const string& presc, const string& visitNotes) {
        recordId = recId;
        patientId = patId;
        doctorId = docId;
        date = visitDate;
        diagnosis = diag;
        prescription = presc;
        notes = visitNotes;
    }

    // Getters
    int      getRecordId()     const { return recordId; }
    int      getPatientId()    const { return patientId; }
    int      getDoctorId()     const { return doctorId; }
    DateTime getDate()         const { return date; }
    string   getDiagnosis()    const { return diagnosis; }
    string   getPrescription() const { return prescription; }
    string   getNotes()        const { return notes; }

    // Print the record in a readable multi-line format
    void display() const {
        cout << "  Rec#" << recordId << " | " << date.toString() << " | Dr." << doctorId << "\n"
            << "  Diagnosis    : " << diagnosis << "\n"
            << "  Prescription : " << prescription << "\n"
            << "  Notes        : " << notes << "\n";
    }

    // Save to file as pipe-separated values
    // Note: we replace '|' in text fields with ';' to avoid breaking the format
    string serialize() const {
        // Helper: replace pipe characters in a string so the format stays safe
        auto replacePipes = [](string text) {
            replace(text.begin(), text.end(), '|', ';');
            return text;
            };

        return to_string(recordId) + "|" + to_string(patientId) + "|" +
            to_string(doctorId) + "|" + date.serialize() + "|" +
            replacePipes(diagnosis) + "|" +
            replacePipes(prescription) + "|" +
            replacePipes(notes);
    }

    // Read from saved line and rebuild MedicalRecord
    static MedicalRecord deserialize(const string& line) {
        istringstream stream(line);
        string token;
        vector<string> parts;

        while (getline(stream, token, '|')) {
            parts.push_back(token);
        }

        if (parts.size() < 7)
            throw InvalidDataException("Bad medical record in file.");

        return MedicalRecord(
            stoi(parts[0]),                    // recordId
            stoi(parts[1]),                    // patientId
            stoi(parts[2]),                    // doctorId
            DateTime::deserialize(parts[3]),   // date
            parts[4],                          // diagnosis
            parts[5],                          // prescription
            parts[6]                           // notes
        );
    }
};

// ============================================================
//  PATIENT  (extends Person)
//  A Patient is a Person with blood type, address,
//  and a list of their medical records.
// ============================================================
class Patient : public Person {
    string                bloodType;
    string                address;
    vector<MedicalRecord> medicalHistory; // all records for this patient

public:
    // Default constructor
    Patient() : Person() {}

    // Main constructor
    Patient(int personId, const string& personName, int personAge,
        const string& personPhone, const string& personEmail,
        const string& blood, const string& addr)
        : Person(personId, personName, personAge, personPhone, personEmail)
    {
        bloodType = blood;
        address = addr;
    }

    // Getters
    string getBloodType() const { return bloodType; }
    string getAddress()   const { return address; }

    // Update address
    void setAddress(const string& newAddress) { address = newAddress; }

    // Add a new medical record to this patient's history
    void addMedicalRecord(const MedicalRecord& record) {
        medicalHistory.push_back(record);
    }

    // Get the full list of medical records (read-only)
    const vector<MedicalRecord>& getMedicalHistory() const {
        return medicalHistory;
    }

    // Search through medical records by diagnosis keyword
    vector<MedicalRecord> searchHistory(const string& keyword) const {
        vector<MedicalRecord> results;

        // Convert keyword to lowercase for case-insensitive search
        string lowKeyword = keyword;
        transform(lowKeyword.begin(), lowKeyword.end(), lowKeyword.begin(), ::tolower);

        for (const MedicalRecord& record : medicalHistory) {
            // Convert diagnosis to lowercase too
            string lowDiagnosis = record.getDiagnosis();
            transform(lowDiagnosis.begin(), lowDiagnosis.end(), lowDiagnosis.begin(), ::tolower);

            // If the keyword is found anywhere in the diagnosis, include this record
            if (lowDiagnosis.find(lowKeyword) != string::npos) {
                results.push_back(record);
            }
        }

        return results;
    }

    string getRole() const override { return "Patient"; }

    // Print patient's basic info
    void display() const override {
        Person::display();
        cout << " | Blood:" << bloodType << " | " << address;
    }

    // Print patient info plus all medical records
    void displayWithHistory() const {
        display();
        cout << "\n";

        if (medicalHistory.empty()) {
            cout << "  (No medical history)\n";
            return;
        }

        cout << "  --- Medical History (" << medicalHistory.size() << " record(s)) ---\n";
        for (const MedicalRecord& record : medicalHistory) {
            record.display();
        }
    }

    // Save to file: "PATIENT|id|name|age|phone|email|bloodType|address"
    // Note: medical history is saved separately in the [RECORDS] section
    string serialize() const override {
        return "PATIENT|" + Person::serialize() + "|" + bloodType + "|" + address;
    }

    // Read from saved line and rebuild Patient (without history — that's re-linked during load)
    static Patient deserialize(const string& line) {
        istringstream stream(line);
        string token;
        vector<string> parts;

        while (getline(stream, token, '|')) {
            parts.push_back(token);
        }

        if (parts.size() < 8)
            throw InvalidDataException("Bad patient record in file.");

        // parts[0]="PATIENT", [1]=id, [2]=name, [3]=age, [4]=phone,
        // [5]=email, [6]=bloodType, [7]=address
        return Patient(stoi(parts[1]), parts[2], stoi(parts[3]),
            parts[4], parts[5], parts[6], parts[7]);
    }
};

// ============================================================
//  APPOINTMENT
//  Represents a scheduled meeting between one patient and one doctor.
//  Status lifecycle:  "Scheduled"  →  "Completed"  or  "Cancelled"
// ============================================================
class Appointment {
    int      appointmentId;
    int      patientId;
    int      doctorId;
    DateTime dateTime;
    string   status;  // "Scheduled", "Completed", or "Cancelled"
    string   reason;  // why the patient is visiting

public:
    // Default constructor
    Appointment() {
        appointmentId = 0;
        patientId = 0;
        doctorId = 0;
        status = "Scheduled";
    }

    // Main constructor — always starts with status "Scheduled"
    Appointment(int apptId, int patId, int docId, const DateTime& dt, const string& visitReason) {
        appointmentId = apptId;
        patientId = patId;
        doctorId = docId;
        dateTime = dt;
        status = "Scheduled"; // always starts as Scheduled
        reason = visitReason;
    }

    // Getters
    int      getId()        const { return appointmentId; }
    int      getPatientId() const { return patientId; }
    int      getDoctorId()  const { return doctorId; }
    DateTime getDateTime()  const { return dateTime; }
    string   getStatus()    const { return status; }
    string   getReason()    const { return reason; }

    // Change the status — only accepts the three valid values
    void setStatus(const string& newStatus) {
        if (newStatus != "Scheduled" && newStatus != "Completed" && newStatus != "Cancelled") {
            throw InvalidDataException("Invalid status. Use: Scheduled / Completed / Cancelled.");
        }
        status = newStatus;
    }

    // Print appointment on one line
    void display() const {
        cout << "Appt#" << appointmentId
            << " | Patient:" << patientId
            << " -> Doctor:" << doctorId
            << " | " << dateTime.toString()
            << " | " << status
            << " | " << reason;
    }

    // Save to file
    string serialize() const {
        return to_string(appointmentId) + "|" + to_string(patientId) + "|" +
            to_string(doctorId) + "|" + dateTime.serialize() + "|" +
            status + "|" + reason;
    }

    // Read from saved line and rebuild Appointment
    static Appointment deserialize(const string& line) {
        istringstream stream(line);
        string token;
        vector<string> parts;

        while (getline(stream, token, '|')) {
            parts.push_back(token);
        }

        if (parts.size() < 6)
            throw InvalidDataException("Bad appointment record in file.");

        Appointment appt(stoi(parts[0]), stoi(parts[1]), stoi(parts[2]),
            DateTime::deserialize(parts[3]), parts[5]);
        appt.setStatus(parts[4]);
        return appt;
    }
};

// ============================================================
//  HOSPITAL  (the main manager class)
//  Owns ALL data. Every add/search/update operation goes through here.
// ============================================================
class Hospital {
    string hospitalName;

    // The five main data collections
    vector<Patient>       patients;
    vector<Doctor>        doctors;
    vector<Appointment>   appointments;
    vector<MedicalRecord> allRecords;   // master list of every record
    vector<Department>    departments;

    // Auto-increment ID counters — each entity type has its own counter
    // These are saved to file so they don't reset when you reload
    int nextPatientId = 1;
    int nextDoctorId = 1;
    int nextAppointmentId = 1;
    int nextRecordId = 1;
    int nextDepartmentId = 1;

    // ── PRIVATE SEARCH HELPERS ──────────────────────────────────
    // These scan through vectors and return a pointer to the found item.
    // They return nullptr if nothing is found.
    // 'pointer' means: the caller can modify the found item directly.

    Patient* findPatientById(int id) {
        for (int i = 0; i < (int)patients.size(); i++) {
            if (patients[i].getId() == id) return &patients[i];
        }
        return nullptr; // not found
    }

    Doctor* findDoctorById(int id) {
        for (int i = 0; i < (int)doctors.size(); i++) {
            if (doctors[i].getId() == id) return &doctors[i];
        }
        return nullptr;
    }

    Appointment* findAppointmentById(int id) {
        for (int i = 0; i < (int)appointments.size(); i++) {
            if (appointments[i].getId() == id) return &appointments[i];
        }
        return nullptr;
    }

    Department* findDepartmentById(int id) {
        for (int i = 0; i < (int)departments.size(); i++) {
            if (departments[i].getId() == id) return &departments[i];
        }
        return nullptr;
    }

    // ── SCHEDULING CONFLICT CHECKERS ───────────────────────────
    // Check if a doctor already has an appointment at the given time
    bool doctorHasConflict(int doctorId, const DateTime& dt, int skipApptId = -1) const {
        for (int i = 0; i < (int)appointments.size(); i++) {
            const Appointment& appt = appointments[i];
            // Skip cancelled appointments and the appointment we're editing (if any)
            if (appt.getDoctorId() == doctorId &&
                appt.getId() != skipApptId &&
                appt.getStatus() != "Cancelled" &&
                appt.getDateTime().overlapsWith(dt)) {
                return true; // conflict found
            }
        }
        return false; // no conflict
    }

    // Check if a patient already has an appointment at the given time
    bool patientHasConflict(int patientId, const DateTime& dt, int skipApptId = -1) const {
        for (int i = 0; i < (int)appointments.size(); i++) {
            const Appointment& appt = appointments[i];
            if (appt.getPatientId() == patientId &&
                appt.getId() != skipApptId &&
                appt.getStatus() != "Cancelled" &&
                appt.getDateTime().overlapsWith(dt)) {
                return true;
            }
        }
        return false;
    }

public:
    // Constructor — just sets the hospital name
    explicit Hospital(const string& name) : hospitalName(name) {}

    // ── PUBLIC READ-ONLY ACCESSORS ──────────────────────────────
    // Return a const pointer (cannot be modified through this pointer)
    const Doctor* getDoctor(int id) const {
        for (int i = 0; i < (int)doctors.size(); i++) if (doctors[i].getId() == id) return &doctors[i];
        return nullptr;
    }
    const Patient* getPatient(int id) const {
        for (int i = 0; i < (int)patients.size(); i++) if (patients[i].getId() == id) return &patients[i];
        return nullptr;
    }

    // Find by email (used for login)
    Doctor* findDoctorByEmail(const string& email) {
        for (int i = 0; i < (int)doctors.size(); i++) if (doctors[i].getEmail() == email) return &doctors[i];
        return nullptr;
    }
    Patient* findPatientByEmail(const string& email) {
        for (int i = 0; i < (int)patients.size(); i++) if (patients[i].getEmail() == email) return &patients[i];
        return nullptr;
    }

    // Return read-only reference to the full collections
    const vector<Doctor>& getDoctors()      const { return doctors; }
    const vector<Patient>& getPatients()     const { return patients; }
    const vector<Appointment>& getAppointments() const { return appointments; }

    // ── STATISTICS ──────────────────────────────────────────────
    // Build a text block showing hospital counts — also sent to the AI for insights
    string getStatsString() const {
        int scheduled = 0, completed = 0, cancelled = 0;

        for (int i = 0; i < (int)appointments.size(); i++) {
            string s = appointments[i].getStatus();
            if (s == "Scheduled")  scheduled++;
            else if (s == "Completed")  completed++;
            else if (s == "Cancelled")  cancelled++;
        }

        ostringstream stats;
        stats << "Hospital    : " << hospitalName << "\n"
            << "Departments : " << departments.size() << "\n"
            << "Doctors     : " << doctors.size() << "\n"
            << "Patients    : " << patients.size() << "\n"
            << "Appointments: " << appointments.size() << "\n"
            << "  Scheduled : " << scheduled << "\n"
            << "  Completed : " << completed << "\n"
            << "  Cancelled : " << cancelled << "\n"
            << "Med Records : " << allRecords.size() << "\n";
        return stats.str();
    }

    // ── DEPARTMENT MANAGEMENT ───────────────────────────────────

    void addDepartment(const string& name, const string& location) {
        departments.emplace_back(nextDepartmentId, name, location);
        nextDepartmentId++;
        cout << Color::GREEN << "[OK] Department '" << name << "' added.\n" << Color::RESET;
    }

    void listDepartments() const {
        if (departments.empty()) { cout << "  (No departments registered)\n"; return; }
        for (int i = 0; i < (int)departments.size(); i++) {
            departments[i].display();
        }
    }

    // ── PATIENT MANAGEMENT ─────────────────────────────────────

    void addPatient(const string& name, int age, const string& phone,
        const string& email, const string& bloodType, const string& address) {
        patients.emplace_back(nextPatientId, name, age, phone, email, bloodType, address);
        cout << Color::GREEN << "[OK] Patient '" << name << "' added (ID " << nextPatientId << ").\n" << Color::RESET;
        nextPatientId++;
    }

    void listPatients() const {
        if (patients.empty()) { cout << "  (No patients registered)\n"; return; }
        for (int i = 0; i < (int)patients.size(); i++) {
            patients[i].display();
            cout << "\n";
        }
    }

    void viewPatientHistory(int patientId) {
        Patient* patient = findPatientById(patientId);
        if (patient == nullptr)
            throw NotFoundException("Patient ID " + to_string(patientId));
        cout << "\n=== Patient Record ===\n";
        patient->displayWithHistory();
    }

    void searchPatientByName(const string& keyword) const {
        // Convert keyword to lowercase for case-insensitive search
        string lowKeyword = keyword;
        transform(lowKeyword.begin(), lowKeyword.end(), lowKeyword.begin(), ::tolower);

        bool found = false;
        for (int i = 0; i < (int)patients.size(); i++) {
            string lowName = patients[i].getName();
            transform(lowName.begin(), lowName.end(), lowName.begin(), ::tolower);

            if (lowName.find(lowKeyword) != string::npos) {
                patients[i].display();
                cout << "\n";
                found = true;
            }
        }
        if (!found) cout << "  No patients match '" << keyword << "'.\n";
    }

    void searchPatientHistory(int patientId, const string& keyword) {
        Patient* patient = findPatientById(patientId);
        if (patient == nullptr)
            throw NotFoundException("Patient ID " + to_string(patientId));

        vector<MedicalRecord> results = patient->searchHistory(keyword);
        if (results.empty()) {
            cout << "  No records match '" << keyword << "'.\n";
        }
        else {
            for (int i = 0; i < (int)results.size(); i++) {
                results[i].display();
            }
        }
    }

    void updatePatientAddress(int patientId, const string& newAddress) {
        Patient* patient = findPatientById(patientId);
        if (patient == nullptr)
            throw NotFoundException("Patient ID " + to_string(patientId));
        patient->setAddress(newAddress);
        cout << Color::GREEN << "[OK] Address updated.\n" << Color::RESET;
    }

    // ── DOCTOR MANAGEMENT ──────────────────────────────────────

    void addDoctor(const string& name, int age, const string& phone, const string& email,
        const string& specialization, int deptId, double fee) {
        // Make sure the department exists before adding the doctor
        if (findDepartmentById(deptId) == nullptr)
            throw NotFoundException("Department ID " + to_string(deptId));

        doctors.emplace_back(nextDoctorId, name, age, phone, email, specialization, deptId, fee);
        cout << Color::GREEN << "[OK] Doctor '" << name << "' added (ID " << nextDoctorId << ").\n" << Color::RESET;
        nextDoctorId++;
    }

    void listDoctors() const {
        if (doctors.empty()) { cout << "  (No doctors registered)\n"; return; }
        for (int i = 0; i < (int)doctors.size(); i++) {
            doctors[i].display();
            cout << "\n";
        }
    }

    void searchDoctorBySpec(const string& keyword) const {
        string lowKeyword = keyword;
        transform(lowKeyword.begin(), lowKeyword.end(), lowKeyword.begin(), ::tolower);

        bool found = false;
        for (int i = 0; i < (int)doctors.size(); i++) {
            string lowSpec = doctors[i].getSpecialization();
            transform(lowSpec.begin(), lowSpec.end(), lowSpec.begin(), ::tolower);

            if (lowSpec.find(lowKeyword) != string::npos) {
                doctors[i].display();
                cout << "\n";
                found = true;
            }
        }
        if (!found) cout << "  No doctors match specialty '" << keyword << "'.\n";
    }

    void updateDoctorFee(int doctorId, double newFee) {
        Doctor* doctor = findDoctorById(doctorId);
        if (doctor == nullptr)
            throw NotFoundException("Doctor ID " + to_string(doctorId));
        doctor->setFee(newFee);
        cout << Color::GREEN << "[OK] Fee updated to $" << fixed << setprecision(2) << newFee << "\n" << Color::RESET;
    }

    // ── APPOINTMENT MANAGEMENT ──────────────────────────────────

    void scheduleAppointment(int patientId, int doctorId, const DateTime& dt, const string& reason) {
        // All three entities must exist, and no conflicts allowed
        if (findPatientById(patientId) == nullptr)
            throw NotFoundException("Patient ID " + to_string(patientId));
        if (findDoctorById(doctorId) == nullptr)
            throw NotFoundException("Doctor ID " + to_string(doctorId));
        if (doctorHasConflict(doctorId, dt))
            throw ScheduleConflictException("Doctor is unavailable at that time.");
        if (patientHasConflict(patientId, dt))
            throw ScheduleConflictException("Patient has another appointment at that time.");

        appointments.emplace_back(nextAppointmentId, patientId, doctorId, dt, reason);
        cout << Color::GREEN << "[OK] Appointment scheduled (ID " << nextAppointmentId << ").\n" << Color::RESET;
        nextAppointmentId++;
    }

    void cancelAppointment(int appointmentId) {
        Appointment* appt = findAppointmentById(appointmentId);
        if (appt == nullptr)
            throw NotFoundException("Appointment ID " + to_string(appointmentId));
        appt->setStatus("Cancelled");
        cout << Color::YELLOW << "[OK] Appointment #" << appointmentId << " cancelled.\n" << Color::RESET;
    }

    void completeAppointment(int appointmentId) {
        Appointment* appt = findAppointmentById(appointmentId);
        if (appt == nullptr)
            throw NotFoundException("Appointment ID " + to_string(appointmentId));
        appt->setStatus("Completed");
        cout << Color::GREEN << "[OK] Appointment #" << appointmentId << " marked Completed.\n" << Color::RESET;
    }

    void listAppointments() const {
        if (appointments.empty()) { cout << "  (No appointments)\n"; return; }
        for (int i = 0; i < (int)appointments.size(); i++) {
            appointments[i].display();
            cout << "\n";
        }
    }

    void listApptsByDoctor(int doctorId) const {
        bool found = false;
        for (int i = 0; i < (int)appointments.size(); i++) {
            if (appointments[i].getDoctorId() == doctorId) {
                appointments[i].display();
                cout << "\n";
                found = true;
            }
        }
        if (!found) cout << "  No appointments for Doctor ID " << doctorId << ".\n";
    }

    void listApptsByPatient(int patientId) const {
        bool found = false;
        for (int i = 0; i < (int)appointments.size(); i++) {
            if (appointments[i].getPatientId() == patientId) {
                appointments[i].display();
                cout << "\n";
                found = true;
            }
        }
        if (!found) cout << "  No appointments for Patient ID " << patientId << ".\n";
    }

    // ── MEDICAL RECORD MANAGEMENT ──────────────────────────────

    void addMedicalRecord(int patientId, int doctorId, const DateTime& dt,
        const string& diagnosis, const string& prescription, const string& notes) {
        // Both patient and doctor must exist
        Patient* patient = findPatientById(patientId);
        if (patient == nullptr)
            throw NotFoundException("Patient ID " + to_string(patientId));
        if (findDoctorById(doctorId) == nullptr)
            throw NotFoundException("Doctor ID " + to_string(doctorId));

        // Create the record
        MedicalRecord newRecord(nextRecordId, patientId, doctorId, dt, diagnosis, prescription, notes);

        // Add to master list
        allRecords.push_back(newRecord);

        // ALSO add to the patient's personal history list
        patient->addMedicalRecord(newRecord);

        cout << Color::GREEN << "[OK] Medical record added (Rec# " << nextRecordId << ").\n" << Color::RESET;
        nextRecordId++;
    }

    // ── REPORTS ────────────────────────────────────────────────

    void generateReport() const {
        cout << "\n" << Color::CYAN
            << "============================================\n"
            << "         HOSPITAL STATISTICS REPORT\n"
            << "============================================\n"
            << Color::RESET;
        cout << getStatsString();
        cout << Color::CYAN << "============================================\n" << Color::RESET;
    }

    // ── FILE SAVING ────────────────────────────────────────────

    void saveToFile(const string& filename) const {
        ofstream file(filename);
        if (!file.is_open())
            throw HospitalException("Cannot open file for writing: " + filename);

        // Save the ID counters first so they don't reset on reload
        file << "[COUNTERS]\n"
            << nextPatientId << " "
            << nextDoctorId << " "
            << nextAppointmentId << " "
            << nextRecordId << " "
            << nextDepartmentId << "\n";

        // Save each collection in its own section
        file << "[DEPARTMENTS]\n";
        for (int i = 0; i < (int)departments.size(); i++)
            file << departments[i].serialize() << "\n";

        file << "[DOCTORS]\n";
        for (int i = 0; i < (int)doctors.size(); i++)
            file << doctors[i].serialize() << "\n";

        file << "[PATIENTS]\n";
        for (int i = 0; i < (int)patients.size(); i++)
            file << patients[i].serialize() << "\n";

        // Records are saved separately — the patient history is re-linked on load
        file << "[RECORDS]\n";
        for (int i = 0; i < (int)allRecords.size(); i++)
            file << allRecords[i].serialize() << "\n";

        file << "[APPOINTMENTS]\n";
        for (int i = 0; i < (int)appointments.size(); i++)
            file << appointments[i].serialize() << "\n";

        file.close();
        cout << Color::GREEN << "[OK] Data saved to '" << filename << "'.\n" << Color::RESET;
    }

    // ── FILE LOADING ───────────────────────────────────────────

    void loadFromFile(const string& filename) {
        ifstream file(filename);
        if (!file.is_open())
            throw HospitalException("Cannot open file for reading: " + filename);

        // Clear all current data before loading
        patients.clear();
        doctors.clear();
        appointments.clear();
        allRecords.clear();
        departments.clear();

        string line;
        string currentSection = "";

        while (getline(file, line)) {
            // Skip empty lines
            if (line.empty()) continue;

            // Lines starting with '[' are section headers
            if (line.front() == '[') {
                currentSection = line;
                continue;
            }

            // Try to parse the line — skip it with a warning if it fails
            try {
                if (currentSection == "[COUNTERS]") {
                    // Read the 5 ID counters from one line
                    istringstream counterStream(line);
                    counterStream >> nextPatientId >> nextDoctorId
                        >> nextAppointmentId >> nextRecordId >> nextDepartmentId;
                }
                else if (currentSection == "[DEPARTMENTS]") {
                    departments.push_back(Department::deserialize(line));
                }
                else if (currentSection == "[DOCTORS]") {
                    doctors.push_back(Doctor::deserialize(line));
                }
                else if (currentSection == "[PATIENTS]") {
                    patients.push_back(Patient::deserialize(line));
                }
                else if (currentSection == "[RECORDS]") {
                    MedicalRecord record = MedicalRecord::deserialize(line);
                    allRecords.push_back(record);

                    // Re-attach this record to the correct patient's history
                    for (int i = 0; i < (int)patients.size(); i++) {
                        if (patients[i].getId() == record.getPatientId()) {
                            patients[i].addMedicalRecord(record);
                            break;
                        }
                    }
                }
                else if (currentSection == "[APPOINTMENTS]") {
                    appointments.push_back(Appointment::deserialize(line));
                }
            }
            catch (const exception& error) {
                // Skip the bad line and warn — don't crash the whole load
                cerr << Color::YELLOW << "[WARN] Skipping bad record: " << error.what() << "\n" << Color::RESET;
            }
        }

        file.close();
        cout << Color::GREEN << "[OK] Data loaded from '" << filename << "'.\n" << Color::RESET;
    }

    // ── EXPORT HUMAN-READABLE REPORT ───────────────────────────

    void exportReport(const string& filename) const {
        ofstream file(filename);
        if (!file.is_open())
            throw HospitalException("Cannot open file for export: " + filename);

        file << "============================================\n"
            << "   " << hospitalName << " - FULL REPORT\n"
            << "============================================\n\n";

        file << getStatsString() << "\n";

        file << "--- DEPARTMENTS ---\n";
        for (int i = 0; i < (int)departments.size(); i++) {
            file << "  #" << departments[i].getId() << "  "
                << departments[i].getName() << " @ "
                << departments[i].getLocation() << "\n";
        }

        file << "\n--- DOCTORS ---\n";
        for (int i = 0; i < (int)doctors.size(); i++) {
            file << "  ID:" << doctors[i].getId() << " | " << doctors[i].getName()
                << " | " << doctors[i].getSpecialization()
                << " | $" << fixed << setprecision(2) << doctors[i].getFee() << "\n";
        }

        file << "\n--- PATIENTS ---\n";
        for (int i = 0; i < (int)patients.size(); i++) {
            file << "  ID:" << patients[i].getId() << " | " << patients[i].getName()
                << " | Age:" << patients[i].getAge()
                << " | Blood:" << patients[i].getBloodType()
                << " | " << patients[i].getAddress() << "\n";

            const vector<MedicalRecord>& history = patients[i].getMedicalHistory();
            for (int j = 0; j < (int)history.size(); j++) {
                file << "    Rec#" << history[j].getRecordId()
                    << " " << history[j].getDate().toString()
                    << " Dx:" << history[j].getDiagnosis()
                    << " Rx:" << history[j].getPrescription() << "\n";
            }
        }

        file << "\n--- APPOINTMENTS ---\n";
        for (int i = 0; i < (int)appointments.size(); i++) {
            file << "  Appt#" << appointments[i].getId()
                << " P:" << appointments[i].getPatientId()
                << " D:" << appointments[i].getDoctorId()
                << " " << appointments[i].getDateTime().toString()
                << " [" << appointments[i].getStatus() << "] "
                << appointments[i].getReason() << "\n";
        }

        file.close();
        cout << Color::GREEN << "[OK] Report exported to '" << filename << "'.\n" << Color::RESET;
    }
};

// ============================================================
//  INPUT HELPER FUNCTIONS
//  Safe wrappers around cin that loop until valid input is given.
// ============================================================

// Read a whole number. Retries if the user types text instead of a number.
int readInt(const string& prompt) {
    int value;
    while (true) {
        cout << prompt;
        if (cin >> value) {
            // Success: discard the newline left in the buffer
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return value;
        }
        // Failed: clear the error flag and discard the bad input
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << Color::YELLOW << "  Please enter a valid integer.\n" << Color::RESET;
    }
}

// Read a decimal number. Same retry logic as readInt.
double readDouble(const string& prompt) {
    double value;
    while (true) {
        cout << prompt;
        if (cin >> value) {
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            return value;
        }
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << Color::YELLOW << "  Please enter a valid number.\n" << Color::RESET;
    }
}

// Read a full line of text (supports spaces in names/addresses)
string readLine(const string& prompt) {
    string text;
    cout << prompt;
    getline(cin, text);
    return text;
}

// Ask the user to enter a date and time piece by piece
DateTime readDateTime() {
    cout << "  Enter date/time:\n";
    int d = readInt("  Day   : ");
    int m = readInt("  Month : ");
    int y = readInt("  Year  : ");
    int h = readInt("  Hour  : ");
    int mi = readInt("  Min   : ");
    return DateTime(d, m, y, h, mi);
}

// Get the current date/time from the system clock
// Uses different function names for Windows vs Linux
DateTime getCurrentDateTime() {
    time_t now = time(nullptr);
    tm timeInfo = {};

#ifdef _WIN32
    localtime_s(&timeInfo, &now);  // Windows version
#else
    localtime_r(&now, &timeInfo);  // Linux/macOS version
#endif

    return DateTime(
        timeInfo.tm_mday,
        timeInfo.tm_mon + 1,       // tm_mon is 0-based, so add 1
        timeInfo.tm_year + 1900,   // tm_year counts from 1900
        timeInfo.tm_hour,
        timeInfo.tm_min
    );
}

// ============================================================
//  AI CORE FUNCTION
//  Sends a list of messages to the Python backend and
//  returns the AI's text reply.
// ============================================================
string callAI(const json& messages) {
    // Initialize libcurl
    CURL* curl = curl_easy_init();
    if (curl == nullptr) return "[AI Error: curl init failed]";

    // This string will collect the response data
    string responseBuffer;

    // Build the JSON body to send: { "messages": [...] }
    json requestBody;
    requestBody["messages"] = messages;
    string requestBodyText = requestBody.dump(); // convert to text

    // Set HTTP headers
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    // Configure the request
    curl_easy_setopt(curl, CURLOPT_URL, BACKEND_URL.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, requestBodyText.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &responseBuffer);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L); // 60 second timeout

    // Send the request
    CURLcode result = curl_easy_perform(curl);

    // Free memory
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    // If the request succeeded, parse the JSON response
    if (result == CURLE_OK) {
        try {
            json parsedResponse = json::parse(responseBuffer);
            return parsedResponse["response"].get<string>();
        }
        catch (...) {
            return "[AI Error: could not parse backend response]";
        }
    }

    return "[Connection Error: Is backend.py running on port 5000?]";
}

// ============================================================
//  AI TRIAGE
//  Sends patient symptoms to the AI and gets back a department code.
//  Returns one of: "CARDIO", "NEURO", "ORTHO", "PEDS", "GP"
// ============================================================
string aiTriage(const string& symptoms) {
    json messages = json::array();

    // Tell the AI exactly what to do
    messages.push_back({
        {"role",    "system"},
        {"content", "You are a triage AI. Read the symptoms and output "
                    "EXACTLY ONE WORD from this list: CARDIO, NEURO, ORTHO, PEDS, GP."}
        });
    messages.push_back({
        {"role",    "user"},
        {"content", "Symptoms: " + symptoms}
        });

    // Get the AI's answer and convert to uppercase
    string aiAnswer = callAI(messages);
    for (char& c : aiAnswer) c = toupper(c);

    // Check which keyword appears in the answer
    if (aiAnswer.find("CARDIO") != string::npos) return "CARDIO";
    if (aiAnswer.find("NEURO") != string::npos) return "NEURO";
    if (aiAnswer.find("ORTHO") != string::npos) return "ORTHO";
    if (aiAnswer.find("PEDS") != string::npos) return "PEDS";
    if (aiAnswer.find("GP") != string::npos) return "GP";

    // Fallback: if AI didn't give a clear answer, scan the symptoms directly
    string upperSymptoms = symptoms;
    for (char& c : upperSymptoms) c = toupper(c);

    if (upperSymptoms.find("CHEST") != string::npos || upperSymptoms.find("HEART") != string::npos) return "CARDIO";
    if (upperSymptoms.find("HEAD") != string::npos || upperSymptoms.find("BRAIN") != string::npos) return "NEURO";
    if (upperSymptoms.find("BONE") != string::npos || upperSymptoms.find("JOINT") != string::npos ||
        upperSymptoms.find("ARM") != string::npos) return "ORTHO";
    if (upperSymptoms.find("CHILD") != string::npos) return "PEDS";

    return "GP"; // default to General Practitioner
}

// Convert a triage code to the doctor specialty name we search for
string triageToSpecialty(const string& code) {
    if (code == "CARDIO") return "Cardiologist";
    if (code == "NEURO")  return "Neurologist";
    if (code == "ORTHO")  return "Orthopedic";
    if (code == "PEDS")   return "Pediatrician";
    return "General"; // default
}

// ============================================================
//  AI DIAGNOSIS ASSISTANT
//  The doctor types symptoms, the AI suggests a diagnosis and prescription.
// ============================================================
void aiDiagnosisAssistant(const string& doctorName, const string& specialty,
    const string& symptoms, string& outDiagnosis, string& outPrescription)
{
    cout << "\n  [AI] Generating diagnosis suggestion...\n";

    json messages = json::array();
    messages.push_back({
        {"role",    "system"},
        {"content", "You are a medical AI supporting Dr. " + doctorName + " (" + specialty + "). "
                    "Output EXACTLY two lines:\nDIAGNOSIS: <text>\nPRESCRIPTION: <text>"}
        });
    messages.push_back({
        {"role",    "user"},
        {"content", "Symptoms: " + symptoms}
        });

    string aiResult = callAI(messages);
    cout << "\n--- AI Suggestion ---\n" << aiResult << "\n---------------------\n";

    // outDiagnosis and outPrescription are not parsed here (used as display-only in this version)
    (void)outDiagnosis;
    (void)outPrescription;
}

// ============================================================
//  AI ADMIN INSIGHTS
//  Sends hospital statistics to the AI, gets back 4 bullet points.
// ============================================================
void aiAdminInsights(const string& stats) {
    cout << "\n  [AI] Analyzing hospital data...\n";

    json messages = json::array();
    messages.push_back({
        {"role",    "system"},
        {"content", "You are a hospital management AI. Analyze the statistics "
                    "and provide exactly 4 concise bullet-point insights."}
        });
    messages.push_back({
        {"role",    "user"},
        {"content", "Stats:\n" + stats}
        });

    cout << "\n=== AI Admin Insights ===\n" << callAI(messages) << "\n";
}

// ============================================================
//  AI PATIENT SUMMARY
//  Sends the patient's full history to the AI, gets a 3-sentence summary.
// ============================================================
void aiPatientSummary(const Patient& patient) {
    cout << "\n  [AI] Generating health summary...\n";

    // Build the patient data string to send to the AI
    ostringstream patientData;
    patientData << "Patient: " << patient.getName()
        << " | Age: " << patient.getAge()
        << " | Blood:" << patient.getBloodType()
        << "\nHistory:\n";

    const vector<MedicalRecord>& history = patient.getMedicalHistory();
    for (int i = 0; i < (int)history.size(); i++) {
        patientData << "  - Dx: " << history[i].getDiagnosis()
            << "  Rx: " << history[i].getPrescription() << "\n";
    }

    json messages = json::array();
    messages.push_back({
        {"role",    "system"},
        {"content", "Summarize this patient's medical history in 3 sentences, "
                    "highlighting key diagnoses and treatments."}
        });
    messages.push_back({
        {"role",    "user"},
        {"content", patientData.str()}
        });

    cout << "\n=== AI Health Summary ===\n" << callAI(messages) << "\n";
}

// ============================================================
//  AI AUTO-SAVE RECORD
//  After a consultation chat ends, this sends the transcript to the AI
//  and asks it to extract a diagnosis and prescription.
//  Then it saves them as a real MedicalRecord automatically.
// ============================================================
void aiAutoSaveRecord(Hospital& hospital, int patientId, int doctorId,
    const string& chatLog)
{
    cout << "\n  [AI] Extracting medical record from consultation...\n";

    json messages = json::array();
    messages.push_back({
        {"role",    "system"},
        {"content", "Extract the diagnosis and prescription from the consultation log. "
                    "Output EXACTLY in this format (no asterisks, no markdown):\n"
                    "DIAGNOSIS: <concise diagnosis>\n"
                    "PRESCRIPTION: <brief treatment>"}
        });
    messages.push_back({
        {"role",    "user"},
        {"content", "Transcript:\n" + chatLog}
        });

    string aiResult = callAI(messages);

    // Strip any markdown bold markers (*) the AI may add even when told not to
    aiResult.erase(remove(aiResult.begin(), aiResult.end(), '*'), aiResult.end());

    // Default values in case parsing fails
    string extractedDiagnosis = "General Consultation";
    string extractedPrescription = "Follow-up recommended";

    // Helper function to remove leading/trailing spaces from a string
    auto trimSpaces = [](string text) {
        // Remove leading spaces
        while (!text.empty() && isspace((unsigned char)text.front()))
            text.erase(0, 1);
        // Remove trailing spaces
        while (!text.empty() && isspace((unsigned char)text.back()))
            text.pop_back();
        return text;
        };

    // Find where "DIAGNOSIS:" and "PRESCRIPTION:" appear in the response
    size_t diagnosisPos = aiResult.find("DIAGNOSIS:");
    size_t prescriptionPos = aiResult.find("PRESCRIPTION:");

    if (diagnosisPos != string::npos) {
        size_t startPos = diagnosisPos + 10; // skip past "DIAGNOSIS:"
        size_t endPos = (prescriptionPos != string::npos) ? prescriptionPos : aiResult.length();
        extractedDiagnosis = trimSpaces(aiResult.substr(startPos, endPos - startPos));
    }

    if (prescriptionPos != string::npos) {
        size_t startPos = prescriptionPos + 13; // skip past "PRESCRIPTION:"
        extractedPrescription = trimSpaces(aiResult.substr(startPos));
    }

    // Try to save the extracted data as a real medical record
    try {
        hospital.addMedicalRecord(
            patientId, doctorId, getCurrentDateTime(),
            extractedDiagnosis, extractedPrescription,
            "Auto-generated from AI RPG consultation."
        );

        // Show a confirmation box
        cout << "\n  +--------------------------------------------+\n"
            << "  |   MEDICAL RECORD SAVED                     |\n"
            << "  +--------------------------------------------+\n"
            << "  |  Diagnosis   : " << extractedDiagnosis << "\n"
            << "  |  Prescription: " << extractedPrescription << "\n"
            << "  +--------------------------------------------+\n";
    }
    catch (const exception& error) {
        cerr << Color::YELLOW << "[WARN] Could not auto-save record: " << error.what() << "\n" << Color::RESET;
    }
}

// ============================================================
//  RPG DISPLAY HELPERS
//  Small functions that make the RPG look cinematic in the terminal.
// ============================================================

// Print a big section header with a cyan colour box
void printHeader(const string& location, const string& subtitle = "") {
    cout << "\n" << Color::CYAN
        << "====================================================\n"
        << "  >> " << location << "\n";
    if (!subtitle.empty()) cout << "     " << subtitle << "\n";
    cout << "====================================================\n\n"
        << Color::RESET;
}

// Print someone speaking: "[NAME]: text"
void printSpeech(const string& speaker, const string& text) {
    cout << "\n[" << speaker << "]: " << text << "\n";
}

// Print a story event line: "  * text"
void printNarrative(const string& text) {
    cout << "  * " << text << "\n";
}

// Pause and wait for the user to press Enter before continuing
void pauseEnter(const string& message = "") {
    if (message.empty()) {
        cout << "\n  [Press Enter to continue...] " << flush;
    }
    else {
        cout << message << flush;
    }
    cin.ignore(numeric_limits<streamsize>::max(), '\n');
}

// ============================================================
//  ANTI-SCRIPTING FILTER
//  Sometimes the AI "breaks character" and writes dialogue for
//  the human player. This function detects and removes that.
// ============================================================
string cleanAIResponse(string reply, const string& playerName, const string& aiCharacterName) {

    // Step 1: Remove any leading spaces or quote characters
    while (!reply.empty() && (isspace((unsigned char)reply.front()) || reply.front() == '"')) {
        reply.erase(0, 1);
    }

    // Step 2: Remove the AI self-prefix if it put its own name at the start
    // e.g., "Doctor: Hello!" becomes "Hello!"
    vector<string> selfPrefixes = {
        "Doctor:",
        "Dr. " + aiCharacterName + ":",
        aiCharacterName + ":",
        "Sarah:",
        "Receptionist:"
    };
    for (const string& prefix : selfPrefixes) {
        if (reply.find(prefix) == 0) {
            reply = reply.substr(prefix.length());
        }
    }
    // Remove any spaces left at the start after removing the prefix
    while (!reply.empty() && isspace((unsigned char)reply.front())) {
        reply.erase(0, 1);
    }

    // Step 3: THE SCRIPT KILLER
    // If the AI writes the player's name followed by a colon ("John:"),
    // it's trying to write the player's dialogue. CUT everything from there.
    string playerFirstName = playerName.substr(0, playerName.find(' '));

    vector<string> cutPoints = {
        playerName + ":",      // e.g., "John Smith:"
        playerFirstName + ":", // e.g., "John:"
        "Patient:",
        "User:",
        aiCharacterName + ":"  // cut if it starts a second AI "turn"
    };
    for (const string& cutPoint : cutPoints) {
        size_t position = reply.find(cutPoint);
        if (position != string::npos) {
            // Remove everything from this point onwards
            reply = reply.substr(0, position);
        }
    }

    // Step 4: Remove any trailing spaces or quotes
    while (!reply.empty() && (isspace((unsigned char)reply.back()) || reply.back() == '"')) {
        reply.pop_back();
    }

    return reply;
}

// ============================================================
//  RECEPTION RPG FLOW
//  The AI plays Sarah the receptionist for 2 turns.
//  Collects symptoms, runs triage, finds a doctor.
// ============================================================
struct ReceptionResult {
    string symptoms;
    string doctorName;
    string specialty;
    int    assignedDoctorId;
};

ReceptionResult receptionistFlow(Hospital& hospital,
    const string& patientName,
    int patientAge)
{
    printHeader("CITY GENERAL HOSPITAL", "MAIN RECEPTION DESK");
    printNarrative("You push through the revolving glass doors.");
    printNarrative("The receptionist looks up and greets you warmly.");

    // Give the AI its instructions and character
    string systemPrompt =
        "You are Sarah, a receptionist at City General Hospital. "
        "The patient's name is " + patientName + ". "
        "Keep your replies very short (1-2 sentences). "
        "Ask them directly what their medical issue or symptom is.";

    json chatHistory = json::array();
    chatHistory.push_back({ {"role", "system"}, {"content", systemPrompt} });

    // Hard-code Sarah's first line so we don't need to call the AI just for a greeting
    cout << "\n[RECEPTIONIST (Sarah)]: Hello " << patientName
        << "! Welcome to City General Hospital. What brings you in today?\n";
    chatHistory.push_back({
        {"role",    "assistant"},
        {"content", "Hello " + patientName + "! Welcome to City General Hospital. What brings you in today?"}
        });

    // Collect symptoms over 2 turns of conversation
    string allSymptoms = "";
    for (int turn = 0; turn < 2; turn++) {
        cout << "\n[" << patientName << " (you)]: ";
        string userInput;
        getline(cin, userInput);

        // If the user pressed Enter without typing, don't count this turn
        if (userInput.empty()) {
            turn--;
            continue;
        }

        allSymptoms += userInput + " "; // collect all symptom text

        chatHistory.push_back({ {"role", "user"}, {"content", userInput} });

        // Get Sarah's response
        string sarahReply = callAI(chatHistory);
        sarahReply = cleanAIResponse(sarahReply, patientName, "Sarah");

        chatHistory.push_back({ {"role", "assistant"}, {"content", sarahReply} });
        printSpeech("RECEPTIONIST (Sarah)", sarahReply);
    }

    // Run triage to decide which department to send the patient to
    cout << "\n  [Sarah checks doctor availability...]\n";
    string triageCode = aiTriage(allSymptoms);
    string specialty = triageToSpecialty(triageCode);

    // Search for a doctor with the matching specialty
    int    assignedId = -1;
    string assignedName = "General Practitioner";
    string assignedSpec = specialty;

    string lowSpecialty = specialty;
    transform(lowSpecialty.begin(), lowSpecialty.end(), lowSpecialty.begin(), ::tolower);

    const vector<Doctor>& allDoctors = hospital.getDoctors();
    for (int i = 0; i < (int)allDoctors.size(); i++) {
        string lowDocSpec = allDoctors[i].getSpecialization();
        transform(lowDocSpec.begin(), lowDocSpec.end(), lowDocSpec.begin(), ::tolower);

        if (lowDocSpec.find(lowSpecialty) != string::npos) {
            assignedId = allDoctors[i].getId();
            assignedName = allDoctors[i].getName();
            assignedSpec = allDoctors[i].getSpecialization();
            break; // stop at the first match
        }
    }

    // If no specialist found, fall back to the first available doctor
    if (assignedId == -1 && !allDoctors.empty()) {
        assignedId = allDoctors[0].getId();
        assignedName = allDoctors[0].getName();
        assignedSpec = allDoctors[0].getSpecialization();
    }

    // Show the triage result
    cout << "\n  +--------------------------------------------+\n"
        << "  |  TRIAGE RESULT                             |\n"
        << "  |  Routing to : " << left << setw(27) << assignedName << "|\n"
        << "  |  Specialty  : " << setw(27) << assignedSpec << "|\n"
        << "  +--------------------------------------------+\n";

    printSpeech("RECEPTIONIST (Sarah)",
        "Based on what you've told me, I'm routing you to " +
        assignedName + " (" + assignedSpec + "). Nurse Mia will take you there now.");

    return { allSymptoms, assignedName, assignedSpec, assignedId };
}

// ============================================================
//  PATIENT CONSULT CHAT
//  The USER plays the patient. The AI plays the doctor.
//  Returns the full chat log as a string (used to auto-save the record).
// ============================================================
string patientConsultChat(const string& doctorName, const string& specialty,
    const string& patientName, int patientAge,
    const string& bloodType, const string& historyStr,
    const string& symptoms)
{
    printHeader(specialty + " DEPARTMENT", "Dr. " + doctorName + "'s Consulting Room");

    // Give the AI its role and instructions
    string systemPrompt =
        "You are Dr. " + doctorName + ", a " + specialty + ". "
        "Patient: " + patientName + " (Age: " + to_string(patientAge) + "). "
        "Ask exactly ONE question about their symptoms and wait for the answer. "
        "Keep your replies under 2 sentences. Never write dialogue for the patient.";

    json chatHistory = json::array();
    chatHistory.push_back({ {"role", "system"}, {"content", systemPrompt} });

    // Auto-send the patient's opening message
    string openingMessage = "Hello Doctor. I was sent here from reception. My symptoms are: " + symptoms;
    cout << "\n[" << patientName << " (you)]: " << openingMessage << "\n";
    chatHistory.push_back({ {"role", "user"}, {"content", openingMessage} });

    // Get the doctor's first response
    string doctorReply = callAI(chatHistory);
    doctorReply = cleanAIResponse(doctorReply, patientName, doctorName);
    chatHistory.push_back({ {"role", "assistant"}, {"content", doctorReply} });
    printSpeech("DR. " + doctorName, doctorReply);

    cout << "\n  ( Type 'bye' when you are done — your visit will be saved )\n";

    // Start the consultation log (this will be sent to AI at the end to extract diagnosis)
    ostringstream consultLog;
    consultLog << "=== CONSULTATION LOG ===\n"
        << patientName << ": " << openingMessage << "\n"
        << "Dr." << doctorName << ": " << doctorReply << "\n";

    // Chat loop — continues until the patient says bye
    while (true) {
        cout << "\n[" << patientName << " (you)]: ";
        string userInput;
        getline(cin, userInput);

        if (userInput.empty()) continue;

        consultLog << patientName << ": " << userInput << "\n";

        // Check if the patient wants to leave
        string lowInput = userInput;
        transform(lowInput.begin(), lowInput.end(), lowInput.begin(), ::tolower);

        if (lowInput.find("bye") != string::npos ||
            lowInput.find("goodbye") != string::npos ||
            lowInput.find("thank you doc") != string::npos) {
            printNarrative("You gather your things and leave the consulting room.");
            break;
        }

        // Otherwise, send the message to the AI doctor and get a reply
        chatHistory.push_back({ {"role", "user"}, {"content", userInput} });
        doctorReply = callAI(chatHistory);
        doctorReply = cleanAIResponse(doctorReply, patientName, doctorName);
        chatHistory.push_back({ {"role", "assistant"}, {"content", doctorReply} });
        printSpeech("DR. " + doctorName, doctorReply);

        consultLog << "Dr." << doctorName << ": " << doctorReply << "\n";
    }

    return consultLog.str();
}

// ============================================================
//  DOCTOR CONSULT CHAT
//  The USER plays the doctor. The AI plays the patient.
//  Returns the full chat log as a string.
// ============================================================
string doctorConsultChat(const string& doctorName, const string& specialty,
    const string& patientName, int patientAge,
    const string& bloodType, const string& historyStr,
    const string& appointmentReason)
{
    // Give the AI its role (it's playing the patient)
    string systemPrompt =
        "You are " + patientName + ", a patient (Age: " + to_string(patientAge) + "). "
        "You are visiting Dr. " + doctorName + " for: " + appointmentReason + ". "
        "Answer the doctor honestly in 1 or 2 sentences. "
        "Never write dialogue for the doctor.";

    json chatHistory = json::array();
    chatHistory.push_back({ {"role", "system"}, {"content", systemPrompt} });

    // The doctor opens the conversation
    string openingMessage = "Good morning " + patientName +
        ", please have a seat. I'm Dr. " + doctorName +
        ". What brings you in today?";
    cout << "\n[DR. " << doctorName << " (you)]: " << openingMessage << "\n";
    chatHistory.push_back({ {"role", "user"}, {"content", openingMessage} });

    // Get the AI patient's first response
    string patientReply = callAI(chatHistory);
    patientReply = cleanAIResponse(patientReply, "Doctor", patientName);
    chatHistory.push_back({ {"role", "assistant"}, {"content", patientReply} });
    printSpeech(patientName + " (AI Patient)", patientReply);

    cout << "\n  ( Type 'discharge' when done to save record and call next patient )\n";

    // Start the consultation log
    ostringstream consultLog;
    consultLog << "=== CONSULTATION LOG ===\n"
        << "Dr." << doctorName << ": " << openingMessage << "\n"
        << patientName << ": " << patientReply << "\n";

    // Chat loop — continues until the doctor discharges the patient
    while (true) {
        cout << "\n[DR. " << doctorName << " (you)]: ";
        string userInput;
        getline(cin, userInput);

        if (userInput.empty()) continue;

        consultLog << "Dr." << doctorName << ": " << userInput << "\n";

        // Check if the doctor wants to discharge the patient
        string lowInput = userInput;
        transform(lowInput.begin(), lowInput.end(), lowInput.begin(), ::tolower);

        if (lowInput.find("discharge") != string::npos ||
            lowInput.find("end consultation") != string::npos) {
            printNarrative(patientName + " thanks you and leaves the room.");
            break;
        }

        // Otherwise, send to the AI patient and get a reply
        chatHistory.push_back({ {"role", "user"}, {"content", userInput} });
        patientReply = callAI(chatHistory);
        patientReply = cleanAIResponse(patientReply, "Doctor", patientName);
        chatHistory.push_back({ {"role", "assistant"}, {"content", patientReply} });
        printSpeech(patientName + " (AI Patient)", patientReply);

        consultLog << patientName << ": " << patientReply << "\n";
    }

    return consultLog.str();
}

// ============================================================
//  LOGIN SYSTEM
// ============================================================

// The three possible user types (scoped enum — write UserRole::ADMIN)
enum class UserRole { ADMIN, DOCTOR, PATIENT, NONE };

// Data about who is currently logged in
struct Session {
    UserRole role = UserRole::NONE;
    int      entityId = 0;    // the doctor or patient ID (0 for admin)
    string   displayName = "";   // shown in menus
};

// Show the login screen and return a Session based on what the user types
Session doLogin(Hospital& hospital) {
    cout << "\n" << Color::BOLD
        << "+--------------------------------------------+\n"
        << "|        HOSPITAL SYSTEM  --  LOGIN          |\n"
        << "+--------------------------------------------+\n"
        << "|  Admin  : admin / admin123                 |\n"
        << "|  Doctor : email / doctor123                |\n"
        << "|  Patient: email / patient123               |\n"
        << "|  Type 'exit' to quit.                      |\n"
        << "+--------------------------------------------+\n"
        << Color::RESET;

    string username = readLine("Username: ");

    // If the user types 'exit', return a special "quit" session
    if (username == "exit" || username == "EXIT") {
        return { UserRole::NONE, 0, "" };
    }

    string password = readLine("Password: ");

    // Check if it's the admin
    if (username == "admin" && password == "admin123") {
        return { UserRole::ADMIN, 0, "Administrator" };
    }

    // Check if it's a doctor (login with email)
    Doctor* doctor = hospital.findDoctorByEmail(username);
    if (doctor != nullptr && password == "doctor123") {
        return { UserRole::DOCTOR, doctor->getId(), doctor->getName() };
    }

    // Check if it's a patient (login with email)
    Patient* patient = hospital.findPatientByEmail(username);
    if (patient != nullptr && password == "patient123") {
        return { UserRole::PATIENT, patient->getId(), patient->getName() };
    }

    // None matched
    cout << Color::RED << "[!] Invalid credentials. Please try again.\n" << Color::RESET;
    return { UserRole::NONE, -1, "" }; // -1 means "retry login", 0 means "quit"
}

// ============================================================
//  ADMIN MENU
// ============================================================
void adminMenu(Hospital& hospital) {
    int choice = 0;

    do {
        cout << "\n" << Color::BOLD
            << "+--------------------------------------------+\n"
            << "|  ADMIN: CITY GENERAL HOSPITAL SYSTEM       |\n"
            << "+--------------------------------------------+\n"
            << Color::RESET
            << "| PATIENT           | DOCTOR                 |\n"
            << "|  1. Add patient   |  6. Add doctor         |\n"
            << "|  2. List all      |  7. List all           |\n"
            << "|  3. View history  |  8. Search by spec     |\n"
            << "|  4. Search name   | 24. Update doctor fee  |\n"
            << "|  5. Search hist   |                        |\n"
            << "| 25. Update addr   | DEPARTMENT             |\n"
            << "|                   | 16. Add dept           |\n"
            << "| APPOINTMENT       | 17. List depts         |\n"
            << "|  9. Schedule      |                        |\n"
            << "| 10. Cancel        | MEDICAL RECORD         |\n"
            << "| 11. Complete      | 15. Add record         |\n"
            << "| 12. List all      |                        |\n"
            << "| 13. By doctor     | REPORTS & FILES        |\n"
            << "| 14. By patient    | 18. Statistics         |\n"
            << "|                   | 19. Save to file       |\n"
            << "|                   | 20. Load from file     |\n"
            << "|                   | 21. Export report      |\n"
            << "+--------------------------------------------+\n"
            << "|  AI FEATURES                               |\n"
            << "| 22. AI Hospital Insights                   |\n"
            << "| 23. AI Patient Summary (by ID)             |\n"
            << "|  0. Logout                                 |\n"
            << "+--------------------------------------------+\n";

        choice = readInt("Choice: ");

        try {
            switch (choice) {
            case  1:
                hospital.addPatient(
                    readLine("Name  : "), readInt("Age   : "),
                    readLine("Phone : "), readLine("Email : "),
                    readLine("Blood : "), readLine("Addr  : ")
                );
                break;
            case  2: hospital.listPatients();  break;
            case  3: hospital.viewPatientHistory(readInt("Patient ID: ")); break;
            case  4: hospital.searchPatientByName(readLine("Name keyword: ")); break;
            case  5: hospital.searchPatientHistory(readInt("Patient ID: "), readLine("Keyword: ")); break;
            case  6:
                hospital.addDoctor(
                    readLine("Name  : "), readInt("Age   : "),
                    readLine("Phone : "), readLine("Email : "),
                    readLine("Spec  : "), readInt("Dept ID: "), readDouble("Fee $: ")
                );
                break;
            case  7: hospital.listDoctors(); break;
            case  8: hospital.searchDoctorBySpec(readLine("Spec keyword: ")); break;
            case  9: hospital.scheduleAppointment(readInt("Patient ID: "), readInt("Doctor ID: "), readDateTime(), readLine("Reason: ")); break;
            case 10: hospital.cancelAppointment(readInt("Appt ID: ")); break;
            case 11: hospital.completeAppointment(readInt("Appt ID: ")); break;
            case 12: hospital.listAppointments(); break;
            case 13: hospital.listApptsByDoctor(readInt("Doctor ID: ")); break;
            case 14: hospital.listApptsByPatient(readInt("Patient ID: ")); break;
            case 15:
                hospital.addMedicalRecord(
                    readInt("Patient ID: "), readInt("Doctor ID: "), readDateTime(),
                    readLine("Diagnosis: "), readLine("Prescription: "), readLine("Notes: ")
                );
                break;
            case 16: hospital.addDepartment(readLine("Name: "), readLine("Location: ")); break;
            case 17: hospital.listDepartments(); break;
            case 18: hospital.generateReport(); break;
            case 19: hospital.saveToFile("hospital_data.txt"); break;
            case 20: hospital.loadFromFile("hospital_data.txt"); break;
            case 21: hospital.exportReport("hospital_report.txt"); break;
            case 22: aiAdminInsights(hospital.getStatsString()); break;
            case 23: {
                const Patient* p = hospital.getPatient(readInt("Patient ID: "));
                if (p != nullptr) aiPatientSummary(*p);
                break;
            }
            case 24: hospital.updateDoctorFee(readInt("Doctor ID: "), readDouble("New fee $: ")); break;
            case 25: hospital.updatePatientAddress(readInt("Patient ID: "), readLine("New address: ")); break;
            case  0: break; // logout
            default: cout << Color::YELLOW << "  Unknown option.\n" << Color::RESET;
            }
        }
        catch (const exception& error) {
            cerr << Color::RED << "\n[ERROR] " << error.what() << "\n" << Color::RESET;
        }

    } while (choice != 0);

    cout << "[Logged out]\n";
}

// ============================================================
//  PATIENT RPG MENU
// ============================================================
void patientRPG(Hospital& hospital, int patientId) {
    const Patient* me = hospital.getPatient(patientId);
    if (me == nullptr) { cerr << "[ERROR] Patient not found.\n"; return; }

    int choice = 0;

    do {
        cout << "\n" << Color::BOLD
            << "+--------------------------------------------+\n"
            << "|  PATIENT PORTAL — " << left << setw(22) << me->getName() << "|\n"
            << "+--------------------------------------------+\n"
            << Color::RESET
            << "|  1. Walk into hospital  (full RPG visit)   |\n"
            << "|  2. View my medical records                |\n"
            << "|  3. View my appointments                   |\n"
            << "|  4. Book appointment  (manual)             |\n"
            << "|  5. Cancel an appointment                  |\n"
            << "|  6. AI Health Summary                      |\n"
            << "|  0. Go home  (logout)                      |\n"
            << "+--------------------------------------------+\n";

        choice = readInt("Choice: ");

        try {
            switch (choice) {
            case 1: {
                // Full RPG hospital visit: reception → doctor → auto-save record
                ReceptionResult reception = receptionistFlow(hospital, me->getName(), me->getAge());

                if (reception.assignedDoctorId == -1) {
                    printNarrative("No doctors available right now. Please try again later.");
                    pauseEnter();
                    break;
                }

                // Build a history summary string to give context to the AI doctor
                ostringstream histSummary;
                const vector<MedicalRecord>& history = me->getMedicalHistory();
                for (int i = 0; i < (int)history.size(); i++) {
                    histSummary << history[i].getDate().toString()
                        << " - " << history[i].getDiagnosis() << "; ";
                }

                pauseEnter("\n  [Nurse Mia is walking you to the doctor... Press Enter]");

                // Run the AI consultation
                string chatLog = patientConsultChat(
                    reception.doctorName, reception.specialty,
                    me->getName(), me->getAge(),
                    me->getBloodType(), histSummary.str(),
                    reception.symptoms
                );

                // Auto-extract and save the medical record
                aiAutoSaveRecord(hospital, patientId, reception.assignedDoctorId, chatLog);

                printNarrative("You walk out of City General Hospital.");
                pauseEnter();
                break;
            }
            case 2: hospital.viewPatientHistory(patientId); pauseEnter(); break;
            case 3: hospital.listApptsByPatient(patientId); pauseEnter(); break;
            case 4:
                hospital.listDoctors();
                hospital.scheduleAppointment(patientId, readInt("Doctor ID: "), readDateTime(), readLine("Reason: "));
                break;
            case 5:
                hospital.listApptsByPatient(patientId);
                hospital.cancelAppointment(readInt("Appt ID: "));
                break;
            case 6: {
                const Patient* p = hospital.getPatient(patientId);
                if (p != nullptr) aiPatientSummary(*p);
                pauseEnter();
                break;
            }
            case 0: break;
            default: cout << Color::YELLOW << "  Unknown option.\n" << Color::RESET;
            }
        }
        catch (const exception& error) {
            cerr << Color::RED << "\n[ERROR] " << error.what() << "\n" << Color::RESET;
        }

    } while (choice != 0);

    cout << "[Logged out]\n";
}

// ============================================================
//  DOCTOR RPG MENU
// ============================================================
void doctorRPG(Hospital& hospital, int doctorId) {
    const Doctor* me = hospital.getDoctor(doctorId);
    if (me == nullptr) { cerr << "[ERROR] Doctor not found.\n"; return; }

    int choice = 0;

    do {
        cout << "\n" << Color::BOLD
            << "+--------------------------------------------+\n"
            << "|  DR. " << left << setw(37) << me->getName() << "|\n"
            << "|  " << setw(43) << me->getSpecialization() << "|\n"
            << "+--------------------------------------------+\n"
            << Color::RESET
            << "|  1. Call next patient  (AI plays patient)  |\n"
            << "|  2. View full schedule                     |\n"
            << "|  3. Review patient file                    |\n"
            << "|  4. AI Diagnosis Tool                      |\n"
            << "|  5. Add medical record  (manual)           |\n"
            << "|  6. Mark appointment complete  (no chat)   |\n"
            << "|  0. End shift  (logout)                    |\n"
            << "+--------------------------------------------+\n";

        choice = readInt("Choice: ");

        try {
            switch (choice) {
            case 1: {
                // Find the next Scheduled appointment for this doctor
                const Appointment* nextAppointment = nullptr;
                const vector<Appointment>& allAppointments = hospital.getAppointments();
                for (int i = 0; i < (int)allAppointments.size(); i++) {
                    if (allAppointments[i].getDoctorId() == doctorId &&
                        allAppointments[i].getStatus() == "Scheduled") {
                        nextAppointment = &allAppointments[i];
                        break;
                    }
                }

                if (nextAppointment == nullptr) {
                    printNarrative("No more patients in the queue. You're done for today.");
                    pauseEnter();
                    break;
                }

                const Patient* patient = hospital.getPatient(nextAppointment->getPatientId());
                cout << "  [NURSE MIA]: Next patient is "
                    << patient->getName() << " | Reason: " << nextAppointment->getReason() << "\n";
                patient->displayWithHistory();

                pauseEnter("\n  [Patient is walking in... Press Enter to begin]");

                // Build patient history summary for the AI
                ostringstream histSummary;
                const vector<MedicalRecord>& history = patient->getMedicalHistory();
                for (int i = 0; i < (int)history.size(); i++) {
                    histSummary << history[i].getDate().toString()
                        << ": " << history[i].getDiagnosis() << "; ";
                }

                // Run the consultation (doctor plays themselves, AI plays the patient)
                string chatLog = doctorConsultChat(
                    me->getName(), me->getSpecialization(),
                    patient->getName(), patient->getAge(),
                    patient->getBloodType(), histSummary.str(),
                    nextAppointment->getReason()
                );

                // Auto-save the record and mark appointment done
                aiAutoSaveRecord(hospital, patient->getId(), doctorId, chatLog);
                hospital.completeAppointment(nextAppointment->getId());
                pauseEnter();
                break;
            }
            case 2: hospital.listApptsByDoctor(doctorId); pauseEnter(); break;
            case 3: {
                const Patient* p = hospital.getPatient(readInt("Patient ID: "));
                if (p != nullptr) p->displayWithHistory();
                pauseEnter();
                break;
            }
            case 4: {
                string diagOut, rxOut;
                aiDiagnosisAssistant(
                    me->getName(), me->getSpecialization(),
                    readLine("Patient symptoms: "),
                    diagOut, rxOut
                );
                pauseEnter();
                break;
            }
            case 5:
                hospital.addMedicalRecord(
                    readInt("Patient ID: "), doctorId, readDateTime(),
                    readLine("Diagnosis: "), readLine("Prescription: "), readLine("Notes: ")
                );
                break;
            case 6: hospital.completeAppointment(readInt("Appt ID: ")); break;
            case 0: break;
            default: cout << Color::YELLOW << "  Unknown option.\n" << Color::RESET;
            }
        }
        catch (const exception& error) {
            cerr << Color::RED << "\n[ERROR] " << error.what() << "\n" << Color::RESET;
        }

    } while (choice != 0);

    cout << "[Logged out]\n";
}

// The admin RPG entry point — shows a header then opens the admin menu
void adminRPG(Hospital& hospital) {
    printHeader("HOSPITAL ADMINISTRATOR'S OFFICE", "City General Hospital");
    hospital.generateReport();
    pauseEnter();
    adminMenu(hospital);
}

// ============================================================
//  MAIN — Program entry point
// ============================================================
int main() {

    // On Windows 10+, activate ANSI colour codes in the terminal
#ifdef _WIN32
    system("chcp 65001 > nul"); // set UTF-8 encoding
    system("");                  // activate VT100 colour mode
#endif

    // Create the hospital
    Hospital hospital("City General Hospital");

    // ── Add the 5 departments ─────────────────────────────────
    hospital.addDepartment("Cardiology", "Block A, Floor 2");
    hospital.addDepartment("Neurology", "Block B, Floor 3");
    hospital.addDepartment("Orthopedics", "Block C, Floor 1");
    hospital.addDepartment("Pediatrics", "Block A, Floor 1");
    hospital.addDepartment("General", "Block B, Floor 1");

    // ── Add the 5 doctors (one per department) ─────────────────
    hospital.addDoctor("Alice Johansson", 45, "555-1001", "alice@hospital.com", "Cardiologist", 1, 150.0);
    hospital.addDoctor("Bob Martinez", 38, "555-1002", "bob@hospital.com", "Neurologist", 2, 175.0);
    hospital.addDoctor("Carol Pham", 50, "555-1003", "carol@hospital.com", "Orthopedic", 3, 200.0);
    hospital.addDoctor("David Osei", 35, "555-1004", "david@hospital.com", "Pediatrician", 4, 120.0);
    hospital.addDoctor("Eve General", 40, "555-1005", "eve@hospital.com", "General Practitioner", 5, 100.0);

    // ── Add the 3 sample patients ──────────────────────────────
    hospital.addPatient("John Smith", 32, "555-2001", "john@email.com", "O+", "12 Elm Street");
    hospital.addPatient("Sara Lee", 27, "555-2002", "sara@email.com", "A-", "34 Oak Avenue");
    hospital.addPatient("Mike Johnson", 55, "555-2003", "mike@email.com", "B+", "56 Pine Road");

    // ── Add some sample appointments and a medical record ──────
    try {
        hospital.scheduleAppointment(1, 1, DateTime(15, 6, 2025, 9, 0), "Chest pain follow-up");
        hospital.scheduleAppointment(2, 2, DateTime(15, 6, 2025, 10, 0), "Migraine evaluation");
        hospital.addMedicalRecord(1, 1, DateTime(10, 5, 2025, 9, 0),
            "Hypertension Stage 1",
            "Lisinopril 10mg daily",
            "Advised sodium reduction and regular exercise.");
    }
    catch (...) {
        // Silently ignore if seed data fails (shouldn't happen with valid data above)
    }

    // ── Show the welcome banner ────────────────────────────────
    cout << "\n" << Color::BOLD << Color::CYAN
        << "+==============================================+\n"
        << "   CITY GENERAL HOSPITAL  -  AI RPG SIM\n"
        << "+==============================================+\n"
        << Color::RESET;

    // ── Main login loop ────────────────────────────────────────
    // Keeps running until the user types "exit"
    while (true) {
        Session session = doLogin(hospital);

        // User typed "exit" → entityId is 0 → quit
        if (session.role == UserRole::NONE && session.entityId == 0) break;

        // Bad credentials → entityId is -1 → show login again
        if (session.role == UserRole::NONE) continue;

        // Route to the correct menu based on the user's role
        if (session.role == UserRole::ADMIN) {
            adminRPG(hospital);
        }
        else if (session.role == UserRole::DOCTOR) {
            doctorRPG(hospital, session.entityId);
        }
        else if (session.role == UserRole::PATIENT) {
            patientRPG(hospital, session.entityId);
        }
    }

    cout << "\nThank you for using City General Hospital System. Goodbye!\n";
    return 0;
}
