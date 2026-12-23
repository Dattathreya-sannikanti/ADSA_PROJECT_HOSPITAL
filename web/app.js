"use strict";

// Client state kept simple; every change still runs through the C++ backend.
let editingPatientId = null;
let allPatients = [];
let patientsById = {};
let cachedQueues = null;
let emergencyFilter = "ALL";
let activityLog = [];
let confirmAction = null;

// Safe DOM helpers (textContent prevents accidental HTML injection).
function clearElement(el) {
    while (el.firstChild) {
        el.removeChild(el.firstChild);
    }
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

function makePatientLinkButton(entry) {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.className = "link-btn";
    btn.textContent = entry.patientName + " (" + entry.patientId + ")";
    btn.title = "View visit history for " + entry.patientId;
    btn.addEventListener("click", function () {
        openVisitHistory(entry.patientId);
    });
    return btn;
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

// Sidebar drawer helpers (mobile)
function setSidebarOpen(open) {
    document.getElementById("sidebar").classList.toggle("open", open);
    document.getElementById("sidebarBackdrop").classList.toggle("hidden", !open);
}

// Page navigation
function navigateTo(pageId, scrollTargetId) {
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

    if (scrollTargetId) {
        setTimeout(function () {
            const el = document.getElementById(scrollTargetId);
            if (el) el.scrollIntoView({ behavior: "smooth", block: "start" });
        }, 40);
    } else {
        window.scrollTo({ top: 0, behavior: "auto" });
    }

    if (pageId === "patientsPage") loadPatients();
    if (pageId === "queuesPage" || pageId === "overviewPage") loadQueues();
}

function openVisitHistory(patientId) {
    document.getElementById("historyPatientId").value = patientId;
    navigateTo("historyPage");
    loadVisitHistory(patientId);
}

function prefillQueueForm(patientId, preferredType) {
    if (patientId) document.getElementById("queuePatientId").value = patientId;
    if (preferredType) {
        const typeSelect = document.getElementById("queueType");
        typeSelect.value = preferredType;
        document.getElementById("priorityField").classList.toggle("hidden", preferredType !== "EMERGENCY");
    }
    navigateTo("queuesPage", "enqueueCard");
    setTimeout(function () {
        if (patientId) document.getElementById("queueSymptoms").focus();
        else document.getElementById("queuePatientId").focus();
    }, 80);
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

// Activity log rendering (shared between Overview top-6 and DSA Activity full 30)
function fillActivityList(container, items) {
    clearElement(container);
    if (items.length === 0) {
        const li = document.createElement("li");
        li.className = "activity-empty";
        li.textContent = "Actions you perform will appear here with the DSA used.";
        container.appendChild(li);
        return;
    }

    items.forEach(function (item) {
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
        container.appendChild(li);
    });
}

function renderActivityLogs() {
    document.getElementById("navActivityCount").textContent = String(activityLog.length);
    fillActivityList(document.getElementById("ovActivityList"), activityLog.slice(0, 6));
    fillActivityList(document.getElementById("activityFullList"), activityLog);
}

function showStatus(message, type, dsaUsed, recordInLog) {
    const banner = document.getElementById("statusBanner");
    const msgEl = document.getElementById("statusMessage");
    const dsaBadge = document.getElementById("lastDsaBadge");

    banner.className = "status-banner " + type;
    msgEl.textContent = dsaUsed ? message + " [DSA: " + dsaUsed + "]" : message;
    if (dsaUsed) {
        dsaBadge.textContent = dsaUsed;
    }

    if (recordInLog !== false) {
        activityLog.unshift({
            message: message,
            type: type,
            dsaUsed: dsaUsed || "",
            time: formatNowTime()
        });
        if (activityLog.length > 30) activityLog.pop();
        renderActivityLogs();
    }
}

function hideStatus() {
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

// Shared Next Patient card builder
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

// Overview rendering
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
    document.getElementById("ovNextServeBtn").disabled = !data.hasNext;

    // Distribution bar counts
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
        const parts = [
            { label: "P1 Critical: " + p1, color: "#c53030" },
            { label: "P2-P3 Moderate: " + p23, color: "#c27803" },
            { label: "P4-P5 Low: " + p45, color: "#64748b" },
            { label: "Normal: " + normCount, color: "#1d5b8c" }
        ];
        parts.forEach(function (part) {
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

    // Emergency top 5 preview
    const ovEmBody = document.getElementById("ovEmergencyBody");
    clearElement(ovEmBody);
    const emPreview = emergency.slice(0, 5);
    if (emPreview.length === 0) {
        ovEmBody.appendChild(makeEmptyRow(3, "No emergency patients waiting."));
    } else {
        emPreview.forEach(function (entry) {
            const tr = document.createElement("tr");
            tr.className = "row-p" + entry.priority;
            const prioCell = document.createElement("td");
            prioCell.appendChild(makePriorityBadge("EMERGENCY", entry.priority));
            tr.appendChild(prioCell);
            const pCell = document.createElement("td");
            pCell.appendChild(makePatientLinkButton(entry));
            tr.appendChild(pCell);
            tr.appendChild(makeCell("#" + entry.queueId, "mono"));
            ovEmBody.appendChild(tr);
        });
    }

    // Normal top 5 preview
    const ovNormBody = document.getElementById("ovNormalBody");
    clearElement(ovNormBody);
    const normPreview = normal.slice(0, 5);
    if (normPreview.length === 0) {
        ovNormBody.appendChild(makeEmptyRow(3, "No normal patients waiting."));
    } else {
        normPreview.forEach(function (entry, idx) {
            const tr = document.createElement("tr");
            tr.appendChild(makeCell(String(idx + 1), "mono"));
            const pCell = document.createElement("td");
            pCell.appendChild(makePatientLinkButton(entry));
            tr.appendChild(pCell);
            tr.appendChild(makeCell("#" + entry.queueId, "mono"));
            ovNormBody.appendChild(tr);
        });
    }
}

// Queues page rendering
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
        tbody.appendChild(makeEmptyRow(6, "No waiting emergency patients at priority P" + emergencyFilter + "."));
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

        const patientCell = document.createElement("td");
        patientCell.appendChild(makePatientLinkButton(entry));
        tr.appendChild(patientCell);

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

        const patientCell = document.createElement("td");
        patientCell.appendChild(makePatientLinkButton(entry));
        tr.appendChild(patientCell);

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
            showStatus(res.data.message || "Failed to load queues.", "error", res.data.dsaUsed);
            return;
        }
        cachedQueues = res.data;
        renderQueuesAll();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Cannot reach C++ server. Start server.exe and refresh http://127.0.0.1:8080.", "error", "", false);
    }
}

// Patients rendering + filters
function renderPatientsTable() {
    const tbody = document.getElementById("patientsTableBody");
    const filterText = document.getElementById("directoryFilter").value.trim().toLowerCase();
    const genderFilter = document.getElementById("directoryGenderFilter").value;
    clearElement(tbody);

    const filtered = allPatients.filter(function (patient) {
        const matchesGender = genderFilter === "ALL" || patient.gender === genderFilter;
        const matchesText = !filterText ||
            patient.patientId.toLowerCase().includes(filterText) ||
            patient.name.toLowerCase().includes(filterText) ||
            patient.phone.includes(filterText);
        return matchesGender && matchesText;
    });

    document.getElementById("directoryShownCount").textContent =
        allPatients.length === 0 ? "" : "(Showing " + filtered.length + " of " + allPatients.length + ")";

    if (allPatients.length === 0) {
        tbody.appendChild(makeEmptyRow(8, "No patients registered yet."));
        return;
    }
    if (filtered.length === 0) {
        tbody.appendChild(makeEmptyRow(8, "No patients match the current filters."));
        return;
    }

    filtered.forEach(function (patient) {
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

        const queueBtn = document.createElement("button");
        queueBtn.type = "button";
        queueBtn.className = "btn btn-accent btn-small";
        queueBtn.textContent = "Queue";
        queueBtn.addEventListener("click", function () {
            prefillQueueForm(patient.patientId);
        });

        const editBtn = document.createElement("button");
        editBtn.type = "button";
        editBtn.className = "btn btn-secondary btn-small";
        editBtn.textContent = "Edit";
        editBtn.addEventListener("click", function () {
            startEditPatient(patient);
        });

        const visitBtn = document.createElement("button");
        visitBtn.type = "button";
        visitBtn.className = "btn btn-secondary btn-small";
        visitBtn.textContent = "Visits";
        visitBtn.addEventListener("click", function () {
            openVisitHistory(patient.patientId);
        });

        const deleteBtn = document.createElement("button");
        deleteBtn.type = "button";
        deleteBtn.className = "btn btn-danger btn-small";
        deleteBtn.textContent = "Delete";
        deleteBtn.addEventListener("click", function () {
            requestDeletePatient(patient.patientId);
        });

        group.appendChild(queueBtn);
        group.appendChild(editBtn);
        group.appendChild(visitBtn);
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
            showStatus(res.data.message || "Failed to load patients.", "error", res.data.dsaUsed);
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
        showStatus("Cannot reach C++ server. Start server.exe and refresh http://127.0.0.1:8080.", "error", "", false);
    }
}

function startEditPatient(patient) {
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
    navigateTo("patientsPage", "patientFormCard");
    setTimeout(function () { document.getElementById("pName").focus(); }, 80);
}

function resetPatientForm() {
    editingPatientId = null;
    document.getElementById("patientForm").reset();
    document.getElementById("patientFormTitle").textContent = "Register Patient";
    document.getElementById("pId").disabled = false;
    document.getElementById("patientSubmitBtn").textContent = "Register Patient";
    document.getElementById("patientCancelEditBtn").classList.add("hidden");
}

async function handlePatientSubmit(event) {
    event.preventDefault();
    const payload = {
        patientId: document.getElementById("pId").value.trim(),
        name: document.getElementById("pName").value.trim(),
        age: document.getElementById("pAge").value.trim(),
        gender: document.getElementById("pGender").value,
        phone: document.getElementById("pPhone").value.trim(),
        address: document.getElementById("pAddress").value.trim()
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
            showStatus(res.data.message || "Could not save patient.", "error", res.data.dsaUsed);
            return;
        }
        showStatus(res.data.message, "success", res.data.dsaUsed);
        resetPatientForm();
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while saving patient.", "error", "");
    }
}

async function handleSearchPatient(event) {
    event.preventDefault();
    const id = document.getElementById("searchPatientId").value.trim();
    const box = document.getElementById("searchResultBox");
    clearElement(box);

    try {
        const res = await apiRequest("/api/patients/" + encodeURIComponent(id));
        if (!res.ok) {
            box.className = "search-box empty";
            box.textContent = res.data.message || "Patient not found.";
            showStatus(res.data.message || "Patient not found.", "error", res.data.dsaUsed);
            return;
        }

        const p = res.data.patient;
        box.className = "search-box";

        const heading = document.createElement("strong");
        heading.textContent = p.name + " (" + p.patientId + ")";
        const details = document.createElement("div");
        details.textContent = p.age + "y, " + p.gender + " • Phone: " + p.phone;
        const addr = document.createElement("div");
        addr.className = "hint";
        addr.textContent = "Address: " + (p.address || "-") + " • Registered: " + (p.createdAt || "-");

        const quickActions = document.createElement("div");
        quickActions.className = "action-group";
        quickActions.style.marginTop = "8px";

        const qBtn = document.createElement("button");
        qBtn.type = "button";
        qBtn.className = "btn btn-accent btn-small";
        qBtn.textContent = "Add to Queue";
        qBtn.addEventListener("click", function () { prefillQueueForm(p.patientId); });

        const vBtn = document.createElement("button");
        vBtn.type = "button";
        vBtn.className = "btn btn-secondary btn-small";
        vBtn.textContent = "View Visits";
        vBtn.addEventListener("click", function () { openVisitHistory(p.patientId); });

        quickActions.appendChild(qBtn);
        quickActions.appendChild(vBtn);

        box.appendChild(heading);
        box.appendChild(details);
        box.appendChild(addr);
        box.appendChild(quickActions);
        showStatus(res.data.message, "success", res.data.dsaUsed);
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while searching patient.", "error", "");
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
            showStatus(res.data.message || "Delete failed.", "error", res.data.dsaUsed);
            return;
        }
        if (editingPatientId === patientId) resetPatientForm();
        showStatus(res.data.message, "success", res.data.dsaUsed);
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while deleting patient.", "error", "");
    }
}

// Queue actions
async function handleEnqueue(event) {
    event.preventDefault();
    const patientId = document.getElementById("queuePatientId").value.trim();
    const queueType = document.getElementById("queueType").value;
    const symptoms = document.getElementById("queueSymptoms").value.trim();
    const priority = Number(document.getElementById("queuePriority").value);

    const path = queueType === "EMERGENCY" ? "/api/queue/emergency" : "/api/queue/normal";
    const payload = queueType === "EMERGENCY"
        ? { patientId: patientId, priority: priority, symptoms: symptoms }
        : { patientId: patientId, symptoms: symptoms };

    try {
        const res = await apiRequest(path, { method: "POST", body: JSON.stringify(payload) });
        if (!res.ok) {
            showStatus(res.data.message || "Could not enqueue patient.", "error", res.data.dsaUsed);
            return;
        }
        showStatus(res.data.message, "success", res.data.dsaUsed);
        document.getElementById("queueSymptoms").value = "";
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while adding to queue.", "error", "");
    }
}

async function handleServeNext(event) {
    event.preventDefault();
    const diagnosis = document.getElementById("serveDiagnosis").value.trim();
    try {
        const res = await apiRequest("/api/queue/serve", {
            method: "POST",
            body: JSON.stringify({ diagnosis: diagnosis })
        });
        if (!res.ok) {
            showStatus(res.data.message || "Could not serve next patient.", "error", res.data.dsaUsed);
            return;
        }
        document.getElementById("serveDiagnosis").value = "";
        showStatus(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while serving patient.", "error", "");
    }
}

async function handleEscalate(queueId, newPriority) {
    try {
        const res = await apiRequest("/api/queue/" + queueId + "/escalate", {
            method: "PATCH",
            body: JSON.stringify({ priority: newPriority })
        });
        if (!res.ok) {
            showStatus(res.data.message || "Priority update failed.", "error", res.data.dsaUsed);
            return;
        }
        showStatus(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while updating priority.", "error", "");
    }
}

function requestCancelQueue(queueId, patientId) {
    openConfirmModal(
        "Cancel Queue Entry #" + queueId,
        "Remove waiting entry #" + queueId + " for " + patientId + "? Their patient record and visit history remain safe.",
        "Cancel Entry",
        function () { handleCancelQueue(queueId); }
    );
}

async function handleCancelQueue(queueId) {
    try {
        const res = await apiRequest("/api/queue/" + queueId, { method: "DELETE" });
        if (!res.ok) {
            showStatus(res.data.message || "Cancel failed.", "error", res.data.dsaUsed);
            return;
        }
        showStatus(res.data.message, "success", res.data.dsaUsed);
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while cancelling queue entry.", "error", "");
    }
}

// Visit history
async function loadVisitHistory(rawId) {
    const id = rawId.trim();
    const infoBox = document.getElementById("historyPatientInfo");
    const statsRow = document.getElementById("historyStatsRow");
    const tbody = document.getElementById("historyTableBody");
    clearElement(tbody);

    try {
        const res = await apiRequest("/api/patients/" + encodeURIComponent(id) + "/visits");
        if (!res.ok) {
            infoBox.classList.add("hidden");
            statsRow.classList.add("hidden");
            tbody.appendChild(makeEmptyRow(5, res.data.message || "No history found."));
            showStatus(res.data.message || "Patient not found.", "error", res.data.dsaUsed);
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
        showStatus("Loaded " + visits.length + " visit(s) for " + p.patientId + ".", "success", res.data.dsaUsed);
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while loading visit history.", "error", "");
    }
}

async function handleReloadFromDB() {
    try {
        const res = await apiRequest("/api/reload", { method: "POST" });
        if (!res.ok) {
            showStatus(res.data.message || "Reload failed.", "error", res.data.dsaUsed);
            return;
        }
        showStatus(res.data.message, "success", res.data.dsaUsed);
        await loadPatients();
        await loadQueues();
    } catch (_err) {
        setConnectionState(false);
        showStatus("Network error while reloading database.", "error", "");
    }
}

// Wire events
document.addEventListener("DOMContentLoaded", function () {
    // Sidebar navigation & mobile drawer
    document.querySelectorAll(".nav-item").forEach(function (btn) {
        btn.addEventListener("click", function () {
            navigateTo(btn.dataset.page);
        });
    });

    document.getElementById("mobileMenuBtn").addEventListener("click", function () {
        const isOpen = document.getElementById("sidebar").classList.contains("open");
        setSidebarOpen(!isOpen);
    });
    document.getElementById("sidebarBackdrop").addEventListener("click", function () {
        setSidebarOpen(false);
    });

    // Cross-page jump links
    document.querySelectorAll("[data-jump-page]").forEach(function (btn) {
        btn.addEventListener("click", function () {
            navigateTo(btn.dataset.jumpPage, btn.dataset.jumpTarget);
        });
    });

    // In-page quick-jump pills
    document.querySelectorAll(".subnav-pill").forEach(function (pill) {
        pill.addEventListener("click", function () {
            const target = document.getElementById(pill.dataset.scroll);
            if (target) target.scrollIntoView({ behavior: "smooth", block: "start" });
        });
    });

    // Page header actions
    document.getElementById("sidebarReloadBtn").addEventListener("click", handleReloadFromDB);
    document.getElementById("ovReloadBtn").addEventListener("click", function () {
        loadPatients().then(loadQueues);
    });
    document.getElementById("ovNewPatientBtn").addEventListener("click", function () {
        resetPatientForm();
        navigateTo("patientsPage", "patientFormCard");
        setTimeout(function () { document.getElementById("pId").focus(); }, 80);
    });
    document.getElementById("ovServeJumpBtn").addEventListener("click", function () {
        navigateTo("queuesPage");
    });
    document.getElementById("ovNextServeBtn").addEventListener("click", function () {
        navigateTo("queuesPage", "nextServeCard");
        setTimeout(function () { document.getElementById("serveDiagnosis").focus(); }, 80);
    });
    document.getElementById("ovQuickEnqueueBtn").addEventListener("click", function () {
        prefillQueueForm("", "NORMAL");
    });

    document.getElementById("qRefreshBtn").addEventListener("click", loadQueues);
    document.getElementById("qAddNormalBtn").addEventListener("click", function () {
        prefillQueueForm("", "NORMAL");
    });
    document.getElementById("qAddEmergencyBtn").addEventListener("click", function () {
        prefillQueueForm("", "EMERGENCY");
    });

    document.getElementById("pRefreshBtn").addEventListener("click", loadPatients);
    document.getElementById("pSearchJumpBtn").addEventListener("click", function () {
        navigateTo("patientsPage", "searchCard");
        setTimeout(function () { document.getElementById("searchPatientId").focus(); }, 80);
    });
    document.getElementById("pNewBtn").addEventListener("click", function () {
        resetPatientForm();
        navigateTo("patientsPage", "patientFormCard");
        setTimeout(function () { document.getElementById("pId").focus(); }, 80);
    });

    document.getElementById("hBackPatientsBtn").addEventListener("click", function () {
        navigateTo("patientsPage");
    });
    document.getElementById("hPrintBtn").addEventListener("click", function () {
        window.print();
    });

    document.getElementById("aReloadBtn").addEventListener("click", handleReloadFromDB);
    document.getElementById("aClearLogBtn").addEventListener("click", function () {
        activityLog = [];
        renderActivityLogs();
    });

    // Queue type toggle & emergency priority filter chips
    document.getElementById("queueType").addEventListener("change", function (event) {
        document.getElementById("priorityField").classList.toggle("hidden", event.target.value !== "EMERGENCY");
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

    // Banner, filters & modal
    document.getElementById("dismissStatusBtn").addEventListener("click", hideStatus);
    document.getElementById("directoryFilter").addEventListener("input", renderPatientsTable);
    document.getElementById("directoryGenderFilter").addEventListener("change", renderPatientsTable);
    document.getElementById("patientCancelEditBtn").addEventListener("click", resetPatientForm);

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

    // Form submissions
    document.getElementById("patientForm").addEventListener("submit", handlePatientSubmit);
    document.getElementById("searchForm").addEventListener("submit", handleSearchPatient);
    document.getElementById("enqueueForm").addEventListener("submit", handleEnqueue);
    document.getElementById("serveForm").addEventListener("submit", handleServeNext);
    document.getElementById("historyForm").addEventListener("submit", function (event) {
        event.preventDefault();
        loadVisitHistory(document.getElementById("historyPatientId").value);
    });

    // Initial load: patients first so Next Patient cards include age/gender immediately.
    renderActivityLogs();
    loadPatients().then(loadQueues);
});
