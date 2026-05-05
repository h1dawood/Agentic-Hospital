# Agentic Hospital

Agentic Hospital is an AI-powered hospital simulation project with a C++ backend, a Python Gemini AI service, and a browser-based GUI.

## Project Structure

- `main.cpp` — core C++ hospital system and RPG flow
- `backend.py` — Flask AI backend powered by Gemini
- `gui.html` — single-file hospital web interface
- `tasks.md` — project documentation and explanation notes

## What the Project Does

This project simulates a hospital with:
- admin, doctor, and patient login roles
- patient, doctor, department, appointment, and medical record management
- appointment conflict checking
- AI triage and consultation assistance
- AI-generated summaries and insights
- data saving, loading, and exporting
- a modern hospital dashboard UI

## Main Features

### Admin Features
- view hospital statistics
- manage departments
- add and search patients
- add and search doctors
- schedule appointments
- manage medical records
- export reports

### Doctor Features

### Patient Features
- view schedule
- consult with patients
- update consultation fee
- review patient files
- add medical records
- use AI diagnosis assistance
- view appointments
- book visits
- view medical records
- cancel appointments
- use AI hospital visit flow
- generate AI health summary

## C++ Application (`main.cpp`)

The C++ program is the main hospital simulation engine.

### Included Libraries

- `<iostream>` for input/output
- `<fstream>` for file saving/loading
- `<sstream>` for string parsing
- `<vector>` for dynamic lists
- `<string>` for text handling
- `<algorithm>` for searching and transforming text
- `<stdexcept>` for exceptions
- `<iomanip>` for formatting output
- `<limits>` for safe input handling
- `<cmath>` for math helpers
- `<ctime>` for system time
- `<cctype>` for character utilities
- `<cstdlib>` for system utilities
- `<curl/curl.h>` for HTTP requests
- `<nlohmann/json.hpp>` for JSON handling

### Core Classes

- `DateTime`
- `Person`
- `Department`
- `Doctor`
- `Patient`
- `MedicalRecord`
- `Appointment`
- `Hospital`

### Core Capabilities

- add and manage entities
- detect scheduling conflicts
- store patient history
- save and load from text files
- generate summary reports
- connect to AI services through libcurl

## AI Backend (`backend.py`)

The Python backend exposes a simple HTTP API for the C++ app.

### Stack

- Flask
- Flask-CORS
- Google Generative AI SDK

### Endpoints

#### `POST /chat`

Accepts a message list and returns Gemini-generated text.

Example request:
```json
{
	"messages": [
		{ "role": "system", "content": "You are a triage AI." },
		{ "role": "user", "content": "Symptoms: chest pain" }
	]
}
```

Example response:

```json
{
	"response": "CARDIO"
}
```

#### `GET /health`

Returns backend status and the active model name.

## Web GUI (`gui.html`)

The GUI is a polished hospital dashboard built with HTML, CSS, and JavaScript.

### Features

- landing page
- login screen
- admin dashboard
- doctor portal
- patient portal
- tables, cards, badges, and modals
- localStorage-based data handling
- responsive layout

### UI Libraries

- Font Awesome for icons
- Google Fonts for typography
- GSAP for animations

## Login Credentials

### Admin

- Username: `admin`
- Password: `admin123`

### Doctor

- Username: `alice@hospital.com`
- Password: `doctor123`

### Patient

- Username: `john@email.com`
- Password: `patient123`

## Installation

### 1. Run the AI backend

Install dependencies:

```bash
pip install flask google-generativeai flask-cors
```

Set your API key:

```bash
set GEMINI_API_KEY=YOUR_KEY_HERE
```

Start the backend:

```bash
python backend.py
```

### 2. Build or run the C++ app

Make sure the following libraries are available:

- libcurl
- nlohmann/json

Then compile and run `main.cpp`.

### 3. Open the GUI

Open `gui.html` in a browser.

## AI-Powered Workflows

- receptionist triage flow
- doctor consultation chat
- patient consultation chat
- automated medical record extraction
- admin hospital insights
- patient medical summary generation

## Notes

- The C++ app expects the backend to run on `http://127.0.0.1:5000/chat`.
- The project uses local storage and file persistence for data handling.
- The GUI is standalone and browser-based.

## Author

ECU ONLY ONE TEAM

## Purpose

This project was built for educational and demonstration purposes as an agentic hospital management and simulation system.
