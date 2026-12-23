-- Synthetic demo dataset for Hospital Patient & Emergency Queue.
-- Requires tables from db/schema.sql to exist first.
-- Warning: clears existing rows in patients, visits, and active_queue before seeding.

PRAGMA foreign_keys = ON;


DELETE FROM active_queue;
DELETE FROM visits;
DELETE FROM patients;

-- 9 synthetic patients covering Male, Female, and Other
INSERT INTO patients (patient_id, name, age, gender, phone, address, created_at) VALUES
('P101', 'Asha Rao',     29, 'Female', '9000000101', '12 MG Road',      '2026-12-20 09:00:00'),
('P102', 'Ravi Kumar',   42, 'Male',   '9000000102', '45 Lake View',    '2026-12-21 14:00:00'),
('P103', 'Kiran Das',    56, 'Other',  '9000000103', '8 Station Road',  '2026-12-21 16:30:00'),
('P104', 'Meera Nair',   34, 'Female', '9000000104', '19 Park Street',  '2026-12-22 08:45:00'),
('P105', 'Arjun Reddy',  23, 'Male',   '9000000105', '77 Hill Colony',  '2026-12-22 11:15:00'),
('P106', 'Sneha Patel',  61, 'Female', '9000000106', '31 Garden Lane',  '2026-12-22 09:50:00'),
('P107', 'Vikram Joshi', 48, 'Male',   '9000000107', '90 Market Square','2026-12-22 16:20:00'),
('P108', 'Divya Menon',  19, 'Female', '9000000108', '5 Residency Ave', '2026-12-23 09:10:00'),
('P109', 'Karthik Iyer', 37, 'Male',   '9000000109', '63 River Bank',   '2026-12-23 09:20:00');

-- 13 visit rows (3 served with diagnoses, 1 cancelled, 9 currently waiting)
INSERT INTO visits (visit_id, patient_id, visit_type, priority_level, symptoms, diagnosis, visited_at) VALUES
(1,  'P101', 'NORMAL',    0, 'Mild fever and fatigue',           'Viral fever, rest and fluids advised',     '2026-12-20 09:15:00'),
(2,  'P102', 'EMERGENCY', 2, 'Severe migraine and nausea',       'Analgesic given, discharged stable',       '2026-12-21 14:20:00'),
(3,  'P106', 'NORMAL',    0, 'Routine BP checkup',               'Normal reading, follow up in 30 days',     '2026-12-22 10:05:00'),
(4,  'P107', 'NORMAL',    0, 'Sprained left wrist',              '',                                         '2026-12-22 16:40:00'),
(5,  'P101', 'EMERGENCY', 1, 'Acute chest pain',                 '',                                         '2026-12-23 09:05:00'),
(6,  'P103', 'EMERGENCY', 1, 'Severe breathing difficulty',      '',                                         '2026-12-23 09:12:00'),
(7,  'P104', 'EMERGENCY', 2, 'Deep laceration on forearm',       '',                                         '2026-12-23 09:20:00'),
(8,  'P105', 'EMERGENCY', 3, 'High fever with chills',           '',                                         '2026-12-23 09:28:00'),
(9,  'P108', 'EMERGENCY', 4, 'Twisted ankle, moderate swelling', '',                                         '2026-12-23 09:35:00'),
(10, 'P109', 'EMERGENCY', 5, 'Minor burn on fingertip',          '',                                         '2026-12-23 09:42:00'),
(11, 'P102', 'NORMAL',    0, 'Seasonal cough and cold',          '',                                         '2026-12-23 09:48:00'),
(12, 'P106', 'NORMAL',    0, 'Prescription refill',              '',                                         '2026-12-23 09:55:00'),
(13, 'P107', 'NORMAL',    0, 'Recurring knee pain',              '',                                         '2026-12-23 10:02:00');

-- 13 active_queue rows matching visits 1-13
INSERT INTO active_queue (queue_id, patient_id, visit_id, queue_type, priority, status, enqueued_at) VALUES
(1,  'P101', 1,  'NORMAL',    0, 'SERVED',    '2026-12-20 09:15:00'),
(2,  'P102', 2,  'EMERGENCY', 2, 'SERVED',    '2026-12-21 14:20:00'),
(3,  'P106', 3,  'NORMAL',    0, 'SERVED',    '2026-12-22 10:05:00'),
(4,  'P107', 4,  'NORMAL',    0, 'CANCELLED', '2026-12-22 16:40:00'),
(5,  'P101', 5,  'EMERGENCY', 1, 'WAITING',   '2026-12-23 09:05:00'),
(6,  'P103', 6,  'EMERGENCY', 1, 'WAITING',   '2026-12-23 09:12:00'),
(7,  'P104', 7,  'EMERGENCY', 2, 'WAITING',   '2026-12-23 09:20:00'),
(8,  'P105', 8,  'EMERGENCY', 3, 'WAITING',   '2026-12-23 09:28:00'),
(9,  'P108', 9,  'EMERGENCY', 4, 'WAITING',   '2026-12-23 09:35:00'),
(10, 'P109', 10, 'EMERGENCY', 5, 'WAITING',   '2026-12-23 09:42:00'),
(11, 'P102', 11, 'NORMAL',    0, 'WAITING',   '2026-12-23 09:48:00'),
(12, 'P106', 12, 'NORMAL',    0, 'WAITING',   '2026-12-23 09:55:00'),
(13, 'P107', 13, 'NORMAL',    0, 'WAITING',   '2026-12-23 10:02:00');

