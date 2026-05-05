
# PART 1: ALL C++ LIBRARIES USED & WHY

Libraries are pre-written code we import using `#include` so we don’t have to reinvent the wheel.

### Standard C++ Libraries (Built-in)
1. **`<iostream>`**: Stands for Input/Output Stream. 
   * *Uses:* `cout` (printing to screen), `cin` (reading keyboard input).
2. **`<fstream>`**: Stands for File Stream.
   * *Uses:* `ifstream` (reading from text files), `ofstream` (writing to text files).
3. **`<sstream>`**: Stands for String Stream.
   * *Uses:* `istringstream` (splitting strings by commas/pipes), `ostringstream` (building a long string piece-by-piece).
4. **`<vector>`**: A smart array that can grow or shrink automatically.
   * *Uses:* `vector<Patient> patients;` stores our list of patients.
5. **`<string>`**: Handles text.
   * *Uses:* Creating `std::string` variables instead of old C-style character arrays.
6. **`<algorithm>`**: Contains math and sorting functions.
   * *Uses:* `transform()` (used to convert text to lowercase for searching), `remove()`, `replace()`.
7. **`<stdexcept>`**: Standard Exceptions.
   * *Uses:* Gives us `std::exception` so we can build custom error crash-handlers.
8. **`<iomanip>`**: Input/Output Manipulation.
   * *Uses:* Formatting text. `setw(2)` makes text 2 characters wide. `setfill('0')` turns "9" into "09" for dates. `fixed` and `setprecision(2)` prints money like `$150.00`.
9. **`<limits>`**: Mathematical limits of data types.
   * *Uses:* `numeric_limits<streamsize>::max()` is used to clear the keyboard buffer if the user types bad input.
10. **`<cmath>`**: Math functions. 
    * *Uses:* `abs()` (absolute value) to find time differences without negative numbers.
11. **`<ctime>`**: System clock.
    * *Uses:* `time()` and `localtime()` to grab today's actual date/time for medical records.
12. **`<cctype>`**: Character types.
    * *Uses:* `toupper()`, `tolower()`, `isspace()` (checks if a character is a space/tab).
13. **`<cstdlib>`**: C Standard Library.
    * *Uses:* `system()` to run Windows command prompt commands (used to enable terminal colors).

### External Libraries (Downloaded)
14. **`<curl/curl.h>`**: Libcurl. A library that lets C++ make HTTP network requests over the internet.
    * *Uses:* Sending data to your Python AI backend on port 5000.
15. **`<nlohmann/json.hpp>`**: JSON library.
    * *Uses:* Allows C++ to easily read and write JSON formats (e.g., `{"role": "user", "content": "hello"}`) which the AI requires.

---

# PART 2: C++ SYNTAX EXPLAINED (The Grammar)

### 1. Variables & Data Types
* **`int`**: Whole numbers (`int age = 32;`).
* **`double`**: Decimal numbers (`double fee = 150.0;`).
* **`string`**: Text (`string name = "John";`).
* **`size_t`**: A special unsigned integer used for memory sizes and string lengths.
* **`auto`**: Tells C++ to guess the variable type automatically.

### 2. References (`&`) and Constants (`const`)
* **Syntax:** `const string& name`
* **Explanation:** Instead of copying a massive string (which is slow), `&` tells C++ to look at the original string. `const` locks it so the function cannot accidentally change it.

### 3. Pointers (`*`) and Arrows (`->`)
* **Syntax:** `Patient* p` and `p->getName()`
* **Explanation:** A pointer (`*`) holds the *memory address* of a variable, not the variable itself. If we find a Patient in our system, we return a pointer to them so we can directly edit their real data. The arrow (`->`) is how you call functions on a pointer.

### 4. Lambdas (Anonymous Functions)
* **Syntax:** `auto replacePipes = [](string text) { ... };`
* **Explanation:** This is a mini-function created inside another function. It doesn't have a normal name. We used it in `MedicalRecord::serialize` as a quick tool to replace `|` symbols.

### 5. Ternary Operator (One-line IF statement)
* **Syntax:** `condition ? true_result : false_result;`
* **Example in code:** `(prescriptionPos != string::npos) ? prescriptionPos : aiResult.length();`
* **Explanation:** "If prescription exists, use its position. Otherwise, use the length of the string."

### 6. Error Handling (`try`, `catch`, `throw`)
* **Explanation:** If code fails, it `throw`s an error. If we don't catch it, the app crashes. We wrap dangerous code in `try { }`, and if it fails, the `catch { }` block handles it gracefully without closing the app.

---

# PART 3: OBJECT-ORIENTED PROGRAMMING (OOP) USED

Your app heavily uses the **4 Pillars of OOP**. If the professor asks about OOP, here is your answer:

### 1. Encapsulation (Data Hiding)
* **What it is:** Wrapping data and functions into a single Class, and hiding the sensitive data using `private` or `protected`.
* **Example:** `class Department` has private variables (`id`, `name`). You cannot do `dept.id = 5`. You must use the public "getter" method: `dept.getId()`. This protects the data from being ruined.

### 2. Inheritance (Parent/Child Classes)
* **What it is:** A child class copies everything from a parent class so we don't repeat code.
* **Example:** `class Doctor : public Person`. The Doctor automatically gets `id`, `name`, and `age` from the `Person` class, but then adds its own variables like `specialization`.

### 3. Polymorphism (Many Forms)
* **What it is:** A child class replacing a parent's function with its own version.
* **Example:** `Person` has a `virtual void display()` function. But `Doctor` has `void display() override`. When you call `display()`, C++ is smart enough to use the Doctor's version (which prints the medical fee) instead of the basic Person version.

### 4. Abstraction (Hiding Complexity)
* **What it is:** The user of a class doesn't need to know *how* it works, only *how to use it*.
* **Example:** The `callAI()` function handles CURL initialization, memory management, and HTTP headers. The rest of the app just calls `callAI(messages)` and gets text back, totally abstracted from the complex networking code.

---

# PART 4: CLEVER TRICKS USED IN YOUR APP

1. **The Input Buffer Clearer:**
   `cin.ignore(numeric_limits<streamsize>::max(), '\n');`
   *Trick:* When a user types a letter instead of a number, `cin` breaks. This trick deletes the bad input and resets `cin` so the program doesn't get stuck in an infinite loop.
2. **Serialization Escaping:**
   *Trick:* We save files separating data with pipes (`|`). E.g., `1|John|32`. But what if a doctor types `Pain in leg | Needs rest`? It would break the file! The app scans user text and converts `|` to `;` before saving.
3. **The Script Killer (`cleanAIResponse`):**
   *Trick:* Sometimes AI "hallucinates" and writes both the Doctor's and the Patient's dialogue. This function searches the AI's output for the player's name (e.g., `John:`). If it finds it, it deletes everything after it, forcing the AI to only speak for itself.
4. **Time Overlap Math (`overlapsWith`):**
   *Trick:* To check if appointments clash, we don't compare days, months, and hours separately (which is very hard). We convert the entire date into "Total Minutes since year 0" and just subtract them. If the difference is `< 30`, they overlap!

---

# PART 5: ALL STRUCTS

A `struct` is a lightweight class, usually used just to group public variables together without complex logic.

1. **`DateTime`**:
   * **Uses:** Holds `day`, `month`, `year`, `hour`, `minute`. Contains helper methods to turn it into a string (`toString()`) and check for scheduling conflicts (`overlapsWith()`).
2. **`Session`**:
   * **Uses:** Returned by the login system. Holds the user's role (Admin, Doctor, or Patient), their database ID, and their Name. The `main()` menu uses this to decide which screen to show.
3. **`ReceptionResult`**:
   * **Uses:** A temporary grouping. When the AI receptionist finishes chatting, she returns the patient's symptoms, the chosen doctor's name, and the doctor's ID all packed into this one struct.

---

# PART 6: ALL CLASSES & THEIR FUNCTIONS

### 1. Error Classes
* **`HospitalException` (Base), `ScheduleConflictException`, `NotFoundException`, `InvalidDataException`**:
  * *Function `what()`*: Returns the exact text of the error so we can print it.

### 2. `Person` (Base Class)
* **Constructors**: Initializes `id`, `name`, `age`, `phone`, `email`. Validates that age is between 1-150.
* **Getters**: `getId()`, `getName()`, etc. (Read-only access).
* **Setters**: `setPhone()`, `setEmail()` (Allows changing data safely).
* **`display()`**: Prints basic info.
* **`serialize()`**: Converts Person data to text for file saving.

### 3. `Department`
* **Getters**: `getId`, `getName`, `getLocation`.
* **`display()` & `serialize() / deserialize()`**.

### 4. `Doctor` (Child of Person)
* **Constructor**: Adds `specialization`, `deptId`, `fee`. Blocks negative fees.
* **`setFee()`**: Updates the price of the visit.
* **`display()`, `serialize() / deserialize()`**: Overridden to include the extra medical fields.

### 5. `Patient` (Child of Person)
* **Variables**: Adds `bloodType`, `address`, and `vector<MedicalRecord> medicalHistory`.
* **`addMedicalRecord()`**: Pushes a new visit into their personal history.
* **`getMedicalHistory()`**: Returns the list of past visits.
* **`searchHistory(keyword)`**: Scans past diagnoses for a word (like "cancer") and returns those records.
* **`displayWithHistory()`**: Prints the patient info PLUS loops through all their past records and prints them.

### 6. `MedicalRecord`
* **Variables**: `recordId`, `patientId`, `doctorId`, `date`, `diagnosis`, `prescription`, `notes`.
* **`display()`**: Neatly prints the record on multiple lines.
* **`serialize() / deserialize()`**: Uses the pipe-replacement trick mentioned above.

### 7. `Appointment`
* **Variables**: `appointmentId`, `patientId`, `doctorId`, `dateTime`, `status`, `reason`.
* **`setStatus(newStatus)`**: Ensures status can *only* be changed to "Scheduled", "Completed", or "Cancelled".

### 8. `Hospital` (The Master Manager)
* **Vectors**: Holds all arrays of Patients, Doctors, Appointments, etc.
* **Counters**: `nextPatientId`, `nextDoctorId`. Ensures every person gets a unique, auto-incrementing ID.
* **Private Finders (`findPatientById`, etc.)**: Internal tools to search arrays and return pointers.
* **Conflict Checkers (`doctorHasConflict`, `patientHasConflict`)**: Logic preventing double-booking.
* **CRUD Functions (`addPatient`, `listDoctors`, `updateDoctorFee`, etc.)**: The main buttons of the system.
* **`saveToFile() / loadFromFile()`**: Loops through all vectors and writes/reads them to a `.txt` file.
* **`getStatsString()`**: Counts how many total patients/doctors/appointments exist and generates a summary text.

---

# PART 7: GLOBAL & HELPER FUNCTIONS

### User Input Helpers
* **`readInt(prompt)`**: Loops until user types a valid integer.
* **`readDouble(prompt)`**: Loops until user types a valid decimal.
* **`readLine(prompt)`**: Safely reads a string with spaces.
* **`getCurrentDateTime()`**: Asks the Windows/Linux operating system what the current actual time is.

### AI Integration Functions
* **`callAI(messages)`**: The heart of the AI. Packages data into JSON, sends it via CURL, and returns the AI's string response.
* **`aiTriage(symptoms)`**: Forces the AI to output exactly one word (CARDIO, NEURO, etc.) based on symptoms.
* **`aiDiagnosisAssistant()`**: Doctor gives symptoms, AI outputs suggested diagnosis and prescription.
* **`aiAdminInsights()`**: Feeds hospital math stats to AI; AI returns 4 bullet points of business advice.
* **`aiPatientSummary()`**: Feeds a patient's whole history to AI; AI summarizes it in 3 sentences.
* **`aiAutoSaveRecord()`**: After a chat, reads the whole transcript, pulls out the medical conclusion, and physically saves a `MedicalRecord` object into the database.

### RPG Chat Flows
* **`receptionistFlow()`**: Simulates a 2-turn conversation with "Sarah". Returns triage routing.
* **`patientConsultChat()`**: You play Patient, AI plays Doctor. Uses `while(true)` until you type "bye".
* **`doctorConsultChat()`**: You play Doctor, AI plays Patient. Runs until you type "discharge".
* **`cleanAIResponse()`**: The anti-scripting text cleaner (explained in Part 4).

### UI Menus
* **`doLogin()`**: Checks user credentials and returns a `Session`.
* **`adminMenu()`, `patientRPG()`, `doctorRPG()`**: Infinite `do-while` loops that print options, ask for a `Choice:`, and trigger the correct Hospital functions using a `switch/case`.