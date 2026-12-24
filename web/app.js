"use strict";

// Client state; every accepted change runs through the C++ backend and SQLite.
let editingPatientId = null;
let allPatients = [];
let patientsById = {};
let activeLookupPatient = null;
let cachedQueues = null;
let emergencyFilter = "ALL";
let activityLog = [];
let confirmAction = null;

// Safe DOM helpers (textContent prevents accidental HTML injection).
function clearElement(el) {
    while (el.firstChild) el.removeChild(el.firstChild);
}

function makeCell(text, className) {
    const td = document.createElement("td");
    td.textContent = text;
    if (className) td.className = className;
    return td;
}

function makeEmptyRow(colSpan, text) {
    const tr = document.createElement("tr");
    const td = document.createElement("td");
    td.colSpan = colSpan;
    td.className = "empty-cell";
    td.textContent = text;
    tr.appendChild(td);
    return tr;
}

function makePriorityBadge(queueType, priority) {
    const span = document.createElement("span");
    if (queueType === "EMERGENCY") {
        span.className = "badge badge-p" + priority;
        span.textContent = "P" + priority;
    } else {
        span.className = "badge badge-normal";
        span.textContent = "NORMAL";
    }
    return span;
}

function makePrioritySelect(defaultValue) {
    const select = document.createElement("select");
    for (let p = 1; p <= 5; p += 1) {
        const option = document.createElement("option");
        option.value = String(p);
        option.textContent = "P" + p;
        if (p === defaultValue) option.selected = true;
        select.appendChild(option);
    }
    return select;
}

function genderCodeFromStored(storedGender) {
    if (storedGender === "Male") return "M";
    if (storedGender === "Female") return "F";
    if (storedGender === "Other") return "O";
    return "";
}

function formatNowTime() {
    return new Date().toLocaleTimeString([], {
        hour: "2-digit",
        minute: "2-digit",
        second: "2-digit"
    });
}

function setConnectionState(online) {
    const dotClass = online ? "status-dot online" : "status-dot offline";
    document.getElementById("serverDot").className = dotClass;
    document.getElementById("mobileDot").className = dotClass;
    document.getElementById("serverStatusText").textContent = online ? "Connected" : "Offline";
}

// ---------- Inline Alerts & Validation ----------
function setFormAlert(alertId, message) {
    const box = document.getElementById(alertId);
    if (!box) return;
    if (!message) {
        box.textContent = "";
        box.className = "form-alert hidden";
        return;
    }
    box.textContent = message;
    box.className = "form-alert";
}

function setFieldError(fieldId, message) {
    const input = document.getElementById(fieldId);
    const errEl = document.getElementById(fieldId + "Error");
    if (input) {
        input.classList.toggle("field-invalid", Boolean(message));
        if (message) input.setAttribute("aria-invalid", "true");
        else input.removeAttribute("aria-invalid");
    }
    if (errEl) {
        errEl.textContent = message || "";
        errEl.classList.toggle("visible", Boolean(message));
    }
}

function clearFormErrors(alertId, fieldIds) {
    setFormAlert(alertId, "");
    fieldIds.forEach(function (id) { setFieldError(id, ""); });
}

function focusField(fieldId) {
    const el = document.getElementById(fieldId);
    if (!el) return;
    el.focus();
    el.scrollIntoView({ behavior: "smooth", block: "center" });
}

function validatePatientId(raw, checkDuplicate) {
    const val = raw.trim();
    if (!val) return "Patient ID is required (e.g., P101).";
    if (/\s/.test(val)) return "Patient ID cannot contain spaces.";
    if (val.length > 32) {
        return "Patient ID must be 32 characters or fewer (currently " + val.length + ").";
    }
    if (!/^[A-Za-z0-9_-]+$/.test(val)) {
        return "Only letters, digits, hyphens (-), or underscores (_) allowed.";
    }
    if (checkDuplicate && !editingPatientId && patientsById[val.toUpperCase()]) {
        return "Patient ID " + val.toUpperCase() + " already exists. Use another ID or click Edit below.";
    }
    return "";
}

function validateAge(raw) {
    const val = raw.trim();
    if (!val) return "Age is required (0 to 130).";
    if (!/^\d+$/.test(val)) {
        return "Whole numbers only (no letters, decimals, or minus signs).";
    }
    const num = Number(val);
    if (num < 0 || num > 130) {
        return "Age must be between 0 and 130 (entered " + val + ").";
    }
    return "";
}

function validateName(raw) {
    const val = raw.trim();
    if (!val) return "Full name is required.";
    if (!/^[A-Za-z .'-]+$/.test(val)) {
        return "Letters only (spaces, dots, hyphens, or apostrophes allowed).";
    }
    if (!/[A-Za-z]/.test(val)) return "Name must contain at least one letter.";
    return "";
}

function validateGender(raw) {
    if (raw !== "M" && raw !== "F" && raw !== "O") return "Please select a gender.";
    return "";
}

function validatePhone(raw) {
    const val = raw.trim();
    if (!val) return "Phone number is required (10 digits).";
    if (/\D/.test(val)) return "Digits only (0-9). Remove letters, spaces, or symbols.";
    if (val.length !== 10) {
        return "Phone number must be exactly 10 digits (currently " + val.length + ").";
    }
    return "";
}

function validateSymptoms(raw) {
    if (!raw.trim()) return "Symptoms are required.";
    return "";
}

function validatePriority(raw) {
    if (!/^[1-5]$/.test(String(raw).trim())) return "Priority must be between 1 and 5.";
    return "";
}

function clearAlertIfNoFieldErrors(changedFieldId) {
    const groups = [
        { alert: "patientFormAlert", fields: ["pId", "pName", "pAge", "pGender", "pPhone", "pAddress"] },
        { alert: "enqueueFormAlert", fields: ["queuePatientId", "queuePriority", "queueSymptoms"] },
        { alert: "directoryAlert", fields: ["directorySearchId"] },
        { alert: "historyFormAlert", fields: ["historyPatientId"] }
    ];
    groups.forEach(function (group) {
        if (group.fields.indexOf(changedFieldId) === -1) return;
        const anyInvalid = group.fields.some(function (id) {
            const node = document.getElementById(id);
            return node && node.getAttribute("aria-invalid") === "true";
        });
        if (!anyInvalid) setFormAlert(group.alert, "");
    });
}

function bindLiveValidation(fieldId, fullCheck, earlyCheck) {
    const el = document.getElementById(fieldId);
    if (!el) return;

    el.addEventListener("input", function () {
        if (el.disabled) return;
        const alreadyInvalid = el.getAttribute("aria-invalid") === "true";
        const msg = alreadyInvalid ? fullCheck(el.value) : (earlyCheck ? earlyCheck(el.value) : "");
        setFieldError(fieldId, msg);
        if (!msg && alreadyInvalid) clearAlertIfNoFieldErrors(fieldId);
    });

    el.addEventListener("blur", function () {
        if (el.disabled) return;
        if (el.value.trim() !== "" || el.getAttribute("aria-invalid") === "true") {
            setFieldError(fieldId, fullCheck(el.value));
        }
    });
}

function routeServerErrorToPatientField(message) {
    const m = message.toLowerCase();
    if (m.indexOf("phone") !== -1) return "pPhone";
    if (m.indexOf("name") !== -1) return "pName";
    if (m.indexOf("age") !== -1) return "pAge";
    if (m.indexOf("gender") !== -1) return "pGender";
    if (m.indexOf("address") !== -1) return "pAddress";
    if (m.indexOf("patient id") !== -1 || m.indexOf("already exists") !== -1 ||
        m.indexOf("duplicate") !== -1 || m.indexOf("not found") !== -1) {
        return "pId";
    }
    return "";
}

function routeServerErrorToQueueField(message) {
    const m = message.toLowerCase();
    if (m.indexOf("symptom") !== -1) return "queueSymptoms";
    if (m.indexOf("priority") !== -1) return "queuePriority";
    if (m.indexOf("patient") !== -1 || m.indexOf("id") !== -1 ||
        m.indexOf("already waiting") !== -1 || m.indexOf("duplicate") !== -1 ||
        m.indexOf("not found") !== -1) {
        return "queuePatientId";
    }
    return "";
}

// ---------- Sidebar & Navigation ----------
function setSidebarOpen(open) {
    document.getElementById("sidebar").classList.toggle("open", open);
    document.getElementById("sidebarBackdrop").classList.toggle("hidden", !open);
}

function navigateTo(pageId) {
    document.querySelectorAll(".nav-item").forEach(function (btn) {
        const isActive = btn.dataset.page === pageId;
        btn.classList.toggle("active", isActive);
        if (isActive) {
            btn.setAttribute("aria-current", "page");
            document.getElementById("mobileTitle").textContent = btn.dataset.title || "Hospital Desk";
        } else {
            btn.removeAttribute("aria-current");
        }
    });

    document.querySelectorAll(".page-view").forEach(function (view) {
        view.classList.toggle("active", view.id === pageId);
    });

    setSidebarOpen(false);
    window.scrollTo({ top: 0, behavior: "auto" });

    if (pageId === "patientsPage") loadPatients();
    if (pageId === "queuesPage" || pageId === "overviewPage") loadQueues();
}

// Confirmation modal
function openConfirmModal(title, message, okLabel, onConfirm) {
    document.getElementById("confirmTitle").textContent = title;
    document.getElementById("confirmMessage").textContent = message;
    document.getElementById("confirmOkBtn").textContent = okLabel;
    confirmAction = onConfirm;
    document.getElementById("confirmModal").classList.remove("hidden");
}

function closeConfirmModal() {
    confirmAction = null;
    document.getElementById("confirmModal").classList.add("hidden");
}

// Activity log (strictly backend DSA requests)
function renderActivityLog() {
    document.getElementById("navActivityCount").textContent = String(activityLog.length);
    const list = document.getElementById("activityFullList");
    clearElement(list);

    if (activityLog.length === 0) {
        const li = document.createElement("li");
        li.className = "activity-empty";
        li.textContent = "Backend DSA actions you perform will appear here.";
        list.appendChild(li);
        return;
    }

    activityLog.forEach(function (item) {
        const li = document.createElement("li");
        li.className = "activity-item";

        const left = document.createElement("div");
        left.className = "activity-left";
        const dot = document.createElement("span");
        dot.className = item.type === "error" ? "activity-dot error" : "activity-dot";
        const msg = document.createElement("span");
        msg.textContent = item.message;
        left.appendChild(dot);
        left.appendChild(msg);

        const right = document.createElement("div");
        right.className = "activity-right";
        if (item.dsaUsed) {
            const tag = document.createElement("span");
            tag.className = "tag";
            tag.textContent = item.dsaUsed;
            right.appendChild(tag);
        }
        const time = document.createElement("span");
        time.className = "mono";
        time.textContent = item.time;
        right.appendChild(time);

        li.appendChild(left);
        li.appendChild(right);
        list.appendChild(li);
    });
}

function recordDsaEvent(message, type, dsaUsed) {
    if (dsaUsed) document.getElementById("lastDsaBadge").textContent = dsaUsed;
    activityLog.unshift({
        message: message,
        type: type,
        dsaUsed: dsaUsed || "",
        time: formatNowTime()
    });
    if (activityLog.length > 30) activityLog.pop();
    renderActivityLog();
}

function showBanner(message, type, dsaUsed) {
    const banner = document.getElementById("statusBanner");
    const msgEl = document.getElementById("statusMessage");
    banner.className = "status-banner " + type;
    banner.setAttribute("role", type === "error" ? "alert" : "status");
    msgEl.textContent = dsaUsed ? message + " [DSA: " + dsaUsed + "]" : message;
}

function hideBanner() {
    document.getElementById("statusBanner").classList.add("hidden");
}

async function apiRequest(path, options) {
    const fetchOptions = options || {};
    fetchOptions.headers = Object.assign(
        { "Content-Type": "application/json" },
        fetchOptions.headers || {}
    );

    const response = await fetch(path, fetchOptions);
    setConnectionState(true);
    let data = {};
    try {
        data = await response.json();
    } catch (_err) {
        data = { ok: false, message: "Invalid JSON response from server." };
    }
    return { ok: response.ok && data.ok !== false, status: response.status, data: data };
}

function updatePatientSuggestions() {
    const list = document.getElementById("patientIdOptions");
    clearElement(list);
    allPatients.forEach(function (patient) {
        const opt = document.createElement("option");
        opt.value = patient.patientId;
        opt.label = patient.name + " (" + patient.age + "y, " + patient.gender + ")";
        list.appendChild(opt);
    });
}

// ---------- Overview & Queues Rendering ----------
function populateNextPatientBox(box, data) {
    clearElement(box);
    if (!data || !data.hasNext || !data.nextPatient) {
        box.className = "next-box empty";
        box.textContent = "No patients waiting in either queue.";
        return;
    }

    const next = data.nextPatient;
    let stateClass = "priority-normal";
    if (next.queueType === "EMERGENCY") {
        stateClass = next.priority === 1 ? "priority-high" : (next.priority <= 3 ? "priority-mid" : "priority-normal");
    }
    box.className = "next-box " + stateClass;

    const headline = document.createElement("div");
    headline.className = "next-headline";
    headline.appendChild(makePriorityBadge(next.queueType, next.priority));

    const nameEl = document.createElement("strong");
    nameEl.textContent = next.patientName;
    const idTag = document.createElement("span");
    idTag.className = "mono hint";
    idTag.textContent = "(" + next.patientId + ")";
    headline.appendChild(nameEl);
    headline.appendChild(idTag);

    const profile = patientsById[next.patientId];
    const details = profile ? " • " + profile.age + "y, " + profile.gender : "";
    const meta = document.createElement("div");
    meta.className = "next-meta";
    meta.textContent = "Ticket #" + next.queueId + details + " • Enqueued: " + next.enqueuedAt;

    box.appendChild(headline);
    box.appendChild(meta);
}

function renderOverview(data) {
    const emergency = data.emergency || [];
    const normal = data.normal || [];
    const total = data.totalWaiting || 0;

    document.getElementById("statEmergency").textContent = String(data.emergencyCount);
    document.getElementById("statNormal").textContent = String(data.normalCount);
    document.getElementById("statTotal").textContent = String(total);
    document.getElementById("statPatients").textContent = String(data.patientCount);
    document.getElementById("navQueuesCount").textContent = String(total);
    document.getElementById("navPatientsCount").textContent = String(data.patientCount);
    document.getElementById("ovDistTotalTag").textContent = total + " waiting";

    populateNextPatientBox(document.getElementById("ovNextBox"), data);

    let p1 = 0;
    let p23 = 0;
    let p45 = 0;
    emergency.forEach(function (entry) {
        if (entry.priority === 1) p1 += 1;
        else if (entry.priority <= 3) p23 += 1;
        else p45 += 1;
    });
    const normCount = normal.length;
    const denom = total > 0 ? total : 1;

    document.getElementById("ovBarEmergencyHigh").style.width = ((p1 / denom) * 100) + "%";
    document.getElementById("ovBarEmergencyMid").style.width = ((p23 / denom) * 100) + "%";
    document.getElementById("ovBarEmergencyLow").style.width = ((p45 / denom) * 100) + "%";
    document.getElementById("ovBarNormal").style.width = ((normCount / denom) * 100) + "%";

    const distText = document.getElementById("ovDistText");
    clearElement(distText);
    if (total === 0) {
        distText.textContent = "No active waiting entries yet.";
    } else {
        [
            { label: "P1 Critical: " + p1, color: "#c53030" },
            { label: "P2-P3 Moderate: " + p23, color: "#c27803" },
            { label: "P4-P5 Low: " + p45, color: "#64748b" },
            { label: "Normal: " + normCount, color: "#1d5b8c" }
        ].forEach(function (part) {
            const span = document.createElement("span");
            span.className = "dist-key";
            const swatch = document.createElement("span");
            swatch.className = "dist-swatch";
            swatch.style.backgroundColor = part.color;
            span.appendChild(swatch);
            span.appendChild(document.createTextNode(part.label));
            distText.appendChild(span);
        });
    }
}

function renderEmergencyQueue(entries) {
    const tbody = document.getElementById("emergencyQueueBody");
    clearElement(tbody);

    if (entries.length === 0) {
        tbody.appendChild(makeEmptyRow(6, "No emergency patients waiting."));
        return;
    }

    const filtered = emergencyFilter === "ALL"
        ? entries
        : entries.filter(function (entry) { return String(entry.priority) === emergencyFilter; });

    if (filtered.length === 0) {
        tbody.appendChild(makeEmptyRow(6, "No emergency patients at priority P" + emergencyFilter + "."));
        return;
    }

    filtered.forEach(function (entry, index) {
        const tr = document.createElement("tr");
        tr.className = "row-p" + entry.priority;
        tr.appendChild(makeCell(String(index + 1), "mono"));
        tr.appendChild(makeCell("#" + entry.queueId, "mono"));

        const prioCell = document.createElement("td");
        prioCell.appendChild(makePriorityBadge("EMERGENCY", entry.priority));
        tr.appendChild(prioCell);

        tr.appendChild(makeCell(entry.patientName + " (" + entry.patientId + ")"));
        tr.appendChild(makeCell(entry.enqueuedAt, "mono"));

        const actCell = document.createElement("td");
        const group = document.createElement("div");
        group.className = "action-group";

        const select = makePrioritySelect(entry.priority);
        const setBtn = document.createElement("button");
        setBtn.type = "button";
        setBtn.className = "btn btn-secondary btn-small";
        setBtn.textContent = "Update";
        setBtn.addEventListener("click", function () {
            handleEscalate(entry.queueId, Number(select.value));
        });

        const cancelBtn = document.createElement("button");
        cancelBtn.type = "button";
        cancelBtn.className = "btn btn-danger btn-small";
        cancelBtn.textContent = "Cancel";
        cancelBtn.addEventListener("click", function () {
            requestCancelQueue(entry.queueId, entry.patientId);
        });

        group.appendChild(select);
        group.appendChild(setBtn);
        group.appendChild(cancelBtn);
        actCell.appendChild(group);
        tr.appendChild(actCell);
        tbody.appendChild(tr);
    });
}

function renderNormalQueue(entries) {
    const tbody = document.getElementById("normalQueueBody");
    clearElement(tbody);

    if (entries.length === 0) {
        tbody.appendChild(makeEmptyRow(5, "No normal patients waiting."));
        return;
    }

    entries.forEach(function (entry, index) {
        const tr = document.createElement("tr");
        tr.appendChild(makeCell(String(index + 1), "mono"));
        tr.appendChild(makeCell("#" + entry.queueId, "mono"));
        tr.appendChild(makeCell(entry.patientName + " (" + entry.patientId + ")"));
        tr.appendChild(makeCell(entry.enqueuedAt, "mono"));

        const actCell = document.createElement("td");
        const group = document.createElement("div");
        group.className = "action-group";

        const select = makePrioritySelect(1);
        const escBtn = document.createElement("button");
        escBtn.type = "button";
        escBtn.className = "btn btn-secondary btn-small";
        escBtn.textContent = "Escalate";
        escBtn.addEventListener("click", function () {
            handleEscalate(entry.queueId, Number(select.value));
        });

        const cancelBtn = document.createElement("button");
        cancelBtn.type = "button";
        cancelBtn.className = "btn btn-danger btn-small";
        cancelBtn.textContent = "Cancel";
        cancelBtn.addEventListener("click", function () {
            requestCancelQueue(entry.queueId, entry.patientId);
        });

        group.appendChild(select);
        group.appendChild(escBtn);
        group.appendChild(cancelBtn);
        actCell.appendChild(group);
        tr.appendChild(actCell);
        tbody.appendChild(tr);
    });
}

function renderQueuesAll() {
    if (!cachedQueues) return;
    renderOverview(cachedQueues);
    populateNextPatientBox(document.getElementById("nextPatientBox"), cachedQueues);
    document.getElementById("serveNextBtn").disabled = !cachedQueues.hasNext;
    renderEmergencyQueue(cachedQueues.emergency || []);
    renderNormalQueue(cachedQueues.normal || []);
}

async function loadQueues() {
    try {
        const res = await apiRequest("/api/queues");
        if (!res.ok) {
            const msg = res.data.message || "Failed to load queues.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        cachedQueues = res.data;
        renderQueuesAll();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach C++ server. Start server.exe and refresh http://127.0.0.1:8080.", "error", "");
    }
}

// ---------- Patients ----------
function renderPatientsTable() {
    const tbody = document.getElementById("patientsTableBody");
    const meta = document.getElementById("directoryMeta");
    const showAllBtn = document.getElementById("directoryShowAllBtn");
    clearElement(tbody);

    const rows = activeLookupPatient ? [activeLookupPatient] : allPatients;
    showAllBtn.classList.toggle("hidden", !activeLookupPatient);

    if (activeLookupPatient) {
        meta.textContent = "(Lookup result: " + activeLookupPatient.patientId + ")";
    } else {
        meta.textContent = "(" + allPatients.length + " total)";
    }

    if (rows.length === 0) {
        tbody.appendChild(makeEmptyRow(8, "No patients registered yet."));
        return;
    }

    rows.forEach(function (patient) {
        const tr = document.createElement("tr");
        tr.appendChild(makeCell(patient.patientId, "mono"));
        tr.appendChild(makeCell(patient.name));
        tr.appendChild(makeCell(String(patient.age), "mono"));
        tr.appendChild(makeCell(patient.gender));
        tr.appendChild(makeCell(patient.phone, "mono"));
        tr.appendChild(makeCell(patient.address || "-"));
        tr.appendChild(makeCell(patient.createdAt || "-", "mono"));

        const actCell = document.createElement("td");
        const group = document.createElement("div");
        group.className = "action-group";

        const editBtn = document.createElement("button");
        editBtn.type = "button";
        editBtn.className = "btn btn-secondary btn-small";
        editBtn.textContent = "Edit";
        editBtn.addEventListener("click", function () { startEditPatient(patient); });

        const deleteBtn = document.createElement("button");
        deleteBtn.type = "button";
        deleteBtn.className = "btn btn-danger btn-small";
        deleteBtn.textContent = "Delete";
        deleteBtn.addEventListener("click", function () { requestDeletePatient(patient.patientId); });

        group.appendChild(editBtn);
        group.appendChild(deleteBtn);
        actCell.appendChild(group);
        tr.appendChild(actCell);
        tbody.appendChild(tr);
    });
}

async function loadPatients() {
    try {
        const res = await apiRequest("/api/patients");
        if (!res.ok) {
            const msg = res.data.message || "Failed to load patients.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        allPatients = res.data.patients || [];
        patientsById = {};
        allPatients.forEach(function (patient) {
            patientsById[patient.patientId] = patient;
        });

        document.getElementById("statPatients").textContent = String(allPatients.length);
        document.getElementById("navPatientsCount").textContent = String(allPatients.length);
        updatePatientSuggestions();
        renderPatientsTable();
        if (cachedQueues) renderQueuesAll();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach C++ server. Start server.exe and refresh http://127.0.0.1:8080.", "error", "");
    }
}

function startEditPatient(patient) {
    clearFormErrors("patientFormAlert", ["pId", "pName", "pAge", "pGender", "pPhone", "pAddress"]);
    editingPatientId = patient.patientId;
    document.getElementById("patientFormTitle").textContent = "Update Patient: " + patient.patientId;
    document.getElementById("pId").value = patient.patientId;
    document.getElementById("pId").disabled = true;
    document.getElementById("pName").value = patient.name;
    document.getElementById("pAge").value = String(patient.age);
    document.getElementById("pGender").value = genderCodeFromStored(patient.gender);
    document.getElementById("pPhone").value = patient.phone;
    document.getElementById("pAddress").value = patient.address || "";
    document.getElementById("patientSubmitBtn").textContent = "Save Changes";
    document.getElementById("patientCancelEditBtn").classList.remove("hidden");
    document.getElementById("patientFormTitle").scrollIntoView({ behavior: "smooth", block: "center" });
    setTimeout(function () { document.getElementById("pName").focus(); }, 80);
}

function resetPatientForm() {
    clearFormErrors("patientFormAlert", ["pId", "pName", "pAge", "pGender", "pPhone", "pAddress"]);
    editingPatientId = null;
    document.getElementById("patientForm").reset();
    document.getElementById("patientFormTitle").textContent = "Register Patient";
    document.getElementById("pId").disabled = false;
    document.getElementById("patientSubmitBtn").textContent = "Register Patient";
    document.getElementById("patientCancelEditBtn").classList.add("hidden");
}

async function handlePatientSubmit(event) {
    event.preventDefault();
    clearFormErrors("patientFormAlert", ["pId", "pName", "pAge", "pGender", "pPhone", "pAddress"]);
    hideBanner();

    const rawId = document.getElementById("pId").value;
    const rawName = document.getElementById("pName").value;
    const rawAge = document.getElementById("pAge").value;
    const rawGender = document.getElementById("pGender").value;
    const rawPhone = document.getElementById("pPhone").value;
    const rawAddress = document.getElementById("pAddress").value;

    const checks = [];
    if (!editingPatientId) checks.push({ id: "pId", msg: validatePatientId(rawId, true) });
    checks.push({ id: "pName", msg: validateName(rawName) });
    checks.push({ id: "pAge", msg: validateAge(rawAge) });
    checks.push({ id: "pGender", msg: validateGender(rawGender) });
    checks.push({ id: "pPhone", msg: validatePhone(rawPhone) });

    const invalid = checks.filter(function (c) { return Boolean(c.msg); });
    if (invalid.length > 0) {
        invalid.forEach(function (c) { setFieldError(c.id, c.msg); });
        setFormAlert(
            "patientFormAlert",
            "Please fix " + invalid.length + " field" + (invalid.length > 1 ? "s" : "") + " highlighted below."
        );
        focusField(invalid[0].id);
        return;
    }

    const payload = {
        patientId: rawId.trim(),
        name: rawName.trim(),
        age: rawAge.trim(),
        gender: rawGender,
        phone: rawPhone.trim(),
        address: rawAddress.trim()
    };

    try {
        const res = editingPatientId
            ? await apiRequest("/api/patients/" + encodeURIComponent(editingPatientId), {
                method: "PUT",
                body: JSON.stringify(payload)
            })
            : await apiRequest("/api/patients", {
                method: "POST",
                body: JSON.stringify(payload)
            });

        if (!res.ok) {
            const msg = res.data.message || "Could not save patient.";
            const targetField = routeServerErrorToPatientField(msg);
            if (targetField) {
                setFieldError(targetField, msg);
                focusField(targetField);
            }
            setFormAlert("patientFormAlert", msg);
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            return;
        }

        activeLookupPatient = null;
        document.getElementById("directorySearchId").value = "";
        clearFormErrors("directoryAlert", ["directorySearchId"]);
        resetPatientForm();
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        setFormAlert("patientFormAlert", "Cannot reach server. Make sure server.exe is running.");
    }
}

async function handleDirectoryLookup(event) {
    event.preventDefault();
    clearFormErrors("directoryAlert", ["directorySearchId"]);
    hideBanner();

    const rawId = document.getElementById("directorySearchId").value;
    if (!rawId.trim()) {
        activeLookupPatient = null;
        renderPatientsTable();
        return;
    }

    const idError = validatePatientId(rawId, false);
    if (idError) {
        setFieldError("directorySearchId", idError);
        setFormAlert("directoryAlert", idError);
        focusField("directorySearchId");
        return;
    }

    try {
        const res = await apiRequest("/api/patients/" + encodeURIComponent(rawId.trim()));
        if (!res.ok) {
            const msg = res.data.message || "Patient not found.";
            setFieldError("directorySearchId", msg);
            setFormAlert("directoryAlert", msg);
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            return;
        }

        activeLookupPatient = res.data.patient;
        renderPatientsTable();
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
    } catch (_err) {
        setConnectionState(false);
        setFormAlert("directoryAlert", "Cannot reach server. Make sure server.exe is running.");
    }
}

function requestDeletePatient(patientId) {
    openConfirmModal(
        "Delete Patient " + patientId,
        "This permanently removes " + patientId + " along with all visit history and waiting queue entries.",
        "Delete Patient",
        function () { handleDeletePatient(patientId); }
    );
}

async function handleDeletePatient(patientId) {
    try {
        const res = await apiRequest(
            "/api/patients/" + encodeURIComponent(patientId),
            { method: "DELETE" }
        );
        if (!res.ok) {
            const msg = res.data.message || "Delete failed.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        if (editingPatientId === patientId) resetPatientForm();
        if (activeLookupPatient && activeLookupPatient.patientId === patientId) {
            activeLookupPatient = null;
            document.getElementById("directorySearchId").value = "";
        }
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach server while deleting patient.", "error", "");
    }
}

// ---------- Queue Actions ----------
async function handleEnqueue(event) {
    event.preventDefault();
    clearFormErrors("enqueueFormAlert", ["queuePatientId", "queuePriority", "queueSymptoms"]);
    hideBanner();

    const rawId = document.getElementById("queuePatientId").value;
    const queueType = document.getElementById("queueType").value;
    const rawSymptoms = document.getElementById("queueSymptoms").value;
    const rawPriority = document.getElementById("queuePriority").value;

    const checks = [
        { id: "queuePatientId", msg: validatePatientId(rawId, false) },
        { id: "queueSymptoms", msg: validateSymptoms(rawSymptoms) }
    ];
    if (queueType === "EMERGENCY") {
        checks.push({ id: "queuePriority", msg: validatePriority(rawPriority) });
    }

    const invalid = checks.filter(function (c) { return Boolean(c.msg); });
    if (invalid.length > 0) {
        invalid.forEach(function (c) { setFieldError(c.id, c.msg); });
        setFormAlert(
            "enqueueFormAlert",
            "Please fix " + invalid.length + " field" + (invalid.length > 1 ? "s" : "") + " highlighted below."
        );
        focusField(invalid[0].id);
        return;
    }

    const path = queueType === "EMERGENCY" ? "/api/queue/emergency" : "/api/queue/normal";
    const payload = queueType === "EMERGENCY"
        ? { patientId: rawId.trim(), priority: Number(rawPriority), symptoms: rawSymptoms.trim() }
        : { patientId: rawId.trim(), symptoms: rawSymptoms.trim() };

    try {
        const res = await apiRequest(path, { method: "POST", body: JSON.stringify(payload) });
        if (!res.ok) {
            const msg = res.data.message || "Could not enqueue patient.";
            const targetField = routeServerErrorToQueueField(msg);
            if (targetField) {
                setFieldError(targetField, msg);
                focusField(targetField);
            }
            setFormAlert("enqueueFormAlert", msg);
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            return;
        }
        document.getElementById("queueSymptoms").value = "";
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        setFormAlert("enqueueFormAlert", "Cannot reach server. Make sure server.exe is running.");
    }
}

async function handleServeNext(event) {
    event.preventDefault();
    clearFormErrors("serveFormAlert", ["serveDiagnosis"]);
    hideBanner();

    const diagnosis = document.getElementById("serveDiagnosis").value.trim();
    try {
        const res = await apiRequest("/api/queue/serve", {
            method: "POST",
            body: JSON.stringify({ diagnosis: diagnosis })
        });
        if (!res.ok) {
            const msg = res.data.message || "Could not serve next patient.";
            setFormAlert("serveFormAlert", msg);
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            return;
        }
        document.getElementById("serveDiagnosis").value = "";
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        setFormAlert("serveFormAlert", "Cannot reach server. Make sure server.exe is running.");
    }
}

async function handleEscalate(queueId, newPriority) {
    try {
        const res = await apiRequest("/api/queue/" + queueId + "/escalate", {
            method: "PATCH",
            body: JSON.stringify({ priority: newPriority })
        });
        if (!res.ok) {
            const msg = res.data.message || "Priority update failed.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach server while updating priority.", "error", "");
    }
}

function requestCancelQueue(queueId, patientId) {
    openConfirmModal(
        "Cancel Ticket #" + queueId,
        "Remove waiting entry #" + queueId + " for " + patientId + "? Their patient record and visit history remain safe.",
        "Cancel Entry",
        function () { handleCancelQueue(queueId); }
    );
}

async function handleCancelQueue(queueId) {
    try {
        const res = await apiRequest("/api/queue/" + queueId, { method: "DELETE" });
        if (!res.ok) {
            const msg = res.data.message || "Cancel failed.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach server while cancelling queue entry.", "error", "");
    }
}

// ---------- Visit History ----------
async function loadVisitHistory(rawId) {
    clearFormErrors("historyFormAlert", ["historyPatientId"]);
    hideBanner();

    const infoBox = document.getElementById("historyPatientInfo");
    const statsRow = document.getElementById("historyStatsRow");
    const tbody = document.getElementById("historyTableBody");

    const idError = validatePatientId(rawId, false);
    if (idError) {
        setFieldError("historyPatientId", idError);
        setFormAlert("historyFormAlert", idError);
        focusField("historyPatientId");
        return;
    }

    clearElement(tbody);
    try {
        const res = await apiRequest("/api/patients/" + encodeURIComponent(rawId.trim()) + "/visits");
        if (!res.ok) {
            const msg = res.data.message || "No history found.";
            infoBox.classList.add("hidden");
            statsRow.classList.add("hidden");
            tbody.appendChild(makeEmptyRow(5, msg));
            setFieldError("historyPatientId", msg);
            setFormAlert("historyFormAlert", msg);
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            return;
        }

        const p = res.data.patient;
        infoBox.classList.remove("hidden");
        infoBox.textContent = p.name + " (" + p.patientId + ") • " + p.age + "y, " + p.gender + " • Phone: " + p.phone;

        const visits = res.data.visits || [];
        let emergencyCount = 0;
        let normalCount = 0;
        visits.forEach(function (visit) {
            if (visit.visitType === "EMERGENCY") emergencyCount += 1;
            else normalCount += 1;
        });

        document.getElementById("hStatTotal").textContent = String(visits.length);
        document.getElementById("hStatEmergency").textContent = String(emergencyCount);
        document.getElementById("hStatNormal").textContent = String(normalCount);
        statsRow.classList.remove("hidden");

        if (visits.length === 0) {
            tbody.appendChild(makeEmptyRow(5, "No visits recorded for this patient yet."));
        } else {
            visits.forEach(function (visit) {
                const tr = document.createElement("tr");
                tr.appendChild(makeCell("#" + visit.visitId, "mono"));
                const typeCell = document.createElement("td");
                typeCell.appendChild(makePriorityBadge(visit.visitType, visit.priorityLevel));
                tr.appendChild(typeCell);
                tr.appendChild(makeCell(visit.symptoms));
                tr.appendChild(makeCell(visit.diagnosis || "-"));
                tr.appendChild(makeCell(visit.visitedAt || "-", "mono"));
                tbody.appendChild(tr);
            });
        }
        const msg = "Loaded " + visits.length + " visit(s) for " + p.patientId + ".";
        recordDsaEvent(msg, "success", res.data.dsaUsed);
        showBanner(msg, "success", res.data.dsaUsed);
    } catch (_err) {
        setConnectionState(false);
        setFormAlert("historyFormAlert", "Cannot reach server. Make sure server.exe is running.");
    }
}

async function handleReloadFromDB() {
    try {
        const res = await apiRequest("/api/reload", { method: "POST" });
        if (!res.ok) {
            const msg = res.data.message || "Reload failed.";
            recordDsaEvent(msg, "error", res.data.dsaUsed);
            showBanner(msg, "error", res.data.dsaUsed);
            return;
        }
        activeLookupPatient = null;
        document.getElementById("directorySearchId").value = "";
        clearFormErrors("directoryAlert", ["directorySearchId"]);
        recordDsaEvent(res.data.message, "success", res.data.dsaUsed);
        showBanner(res.data.message, "success", res.data.dsaUsed);
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showBanner("Cannot reach server while reloading database.", "error", "");
    }
}

// ---------- Wire Events ----------
document.addEventListener("DOMContentLoaded", function () {
    document.querySelectorAll(".nav-item").forEach(function (btn) {
        btn.addEventListener("click", function () { navigateTo(btn.dataset.page); });
    });

    document.getElementById("mobileMenuBtn").addEventListener("click", function () {
        setSidebarOpen(!document.getElementById("sidebar").classList.contains("open"));
    });
    document.getElementById("sidebarBackdrop").addEventListener("click", function () {
        setSidebarOpen(false);
    });

    document.getElementById("sidebarReloadBtn").addEventListener("click", handleReloadFromDB);
    document.getElementById("dismissStatusBtn").addEventListener("click", hideBanner);
    document.getElementById("hPrintBtn").addEventListener("click", function () { window.print(); });
    document.getElementById("aClearLogBtn").addEventListener("click", function () {
        activityLog = [];
        renderActivityLog();
    });

    document.getElementById("queueType").addEventListener("change", function (event) {
        const isEm = event.target.value === "EMERGENCY";
        document.getElementById("priorityField").classList.toggle("hidden", !isEm);
        if (!isEm) setFieldError("queuePriority", "");
    });

    document.querySelectorAll(".filter-chip").forEach(function (chip) {
        chip.addEventListener("click", function () {
            emergencyFilter = chip.dataset.prio;
            document.querySelectorAll(".filter-chip").forEach(function (other) {
                other.classList.toggle("active", other === chip);
            });
            if (cachedQueues) renderEmergencyQueue(cachedQueues.emergency || []);
        });
    });

    document.querySelectorAll(".chip-btn").forEach(function (chip) {
        chip.addEventListener("click", function () {
            document.getElementById("serveDiagnosis").value = chip.dataset.diagnosis;
        });
    });

    document.getElementById("patientCancelEditBtn").addEventListener("click", resetPatientForm);
    document.getElementById("directoryShowAllBtn").addEventListener("click", function () {
        activeLookupPatient = null;
        document.getElementById("directorySearchId").value = "";
        clearFormErrors("directoryAlert", ["directorySearchId"]);
        renderPatientsTable();
    });

    document.getElementById("confirmCancelBtn").addEventListener("click", closeConfirmModal);
    document.getElementById("confirmOkBtn").addEventListener("click", function () {
        const action = confirmAction;
        closeConfirmModal();
        if (action) action();
    });
    document.getElementById("confirmModal").addEventListener("click", function (event) {
        if (event.target.id === "confirmModal") closeConfirmModal();
    });
    document.addEventListener("keydown", function (event) {
        if (event.key === "Escape") {
            closeConfirmModal();
            setSidebarOpen(false);
        }
    });

    // Live inline validation across every form
    bindLiveValidation(
        "pId",
        function (v) { return validatePatientId(v, true); },
        function (v) {
            const t = v.trim();
            if (!t) return "";
            if (/\s/.test(t)) return "Patient ID cannot contain spaces.";
            if (t.length > 32) return "Max 32 characters (currently " + t.length + ").";
            if (!/^[A-Za-z0-9_-]+$/.test(t)) return "Only letters, digits, hyphens (-), or underscores (_) allowed.";
            if (!editingPatientId && patientsById[t.toUpperCase()]) {
                return "Patient ID " + t.toUpperCase() + " already exists.";
            }
            return "";
        }
    );
    bindLiveValidation(
        "pName",
        validateName,
        function (v) {
            const t = v.trim();
            if (!t) return "";
            if (!/^[A-Za-z .'-]+$/.test(t)) return "Letters only (spaces, dots, hyphens, or apostrophes allowed).";
            return "";
        }
    );
    bindLiveValidation(
        "pAge",
        validateAge,
        function (v) {
            const t = v.trim();
            if (!t) return "";
            if (!/^\d+$/.test(t)) return "Whole numbers only (no letters, decimals, or minus signs).";
            if (Number(t) > 130) return "Age must be between 0 and 130 (entered " + t + ").";
            return "";
        }
    );
    bindLiveValidation(
        "pPhone",
        validatePhone,
        function (v) {
            const t = v.trim();
            if (!t) return "";
            if (/\D/.test(t)) return "Digits only (0-9). Remove letters, spaces, or symbols.";
            if (t.length > 10) return "Must be exactly 10 digits (currently " + t.length + ").";
            return "";
        }
    );
    document.getElementById("pGender").addEventListener("change", function (event) {
        const msg = validateGender(event.target.value);
        setFieldError("pGender", msg);
        if (!msg) clearAlertIfNoFieldErrors("pGender");
    });

    bindLiveValidation(
        "queuePatientId",
        function (v) { return validatePatientId(v, false); },
        function (v) {
            const t = v.trim();
            if (!t) return "";
            if (/\s/.test(t) || !/^[A-Za-z0-9_-]{1,32}$/.test(t)) return validatePatientId(v, false);
            return "";
        }
    );
    bindLiveValidation("queueSymptoms", validateSymptoms, null);
    bindLiveValidation("directorySearchId", function (v) { return v.trim() ? validatePatientId(v, false) : ""; }, null);
    bindLiveValidation("historyPatientId", function (v) { return validatePatientId(v, false); }, null);

    // Form submit listeners
    document.getElementById("patientForm").addEventListener("submit", handlePatientSubmit);
    document.getElementById("directorySearchForm").addEventListener("submit", handleDirectoryLookup);
    document.getElementById("enqueueForm").addEventListener("submit", handleEnqueue);
    document.getElementById("serveForm").addEventListener("submit", handleServeNext);
    document.getElementById("historyForm").addEventListener("submit", function (event) {
        event.preventDefault();
        loadVisitHistory(document.getElementById("historyPatientId").value);
    });

    renderActivityLog();
    loadPatients().then(loadQueues);
});
