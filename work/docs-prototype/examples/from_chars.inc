const std::string line = "2026-12-31 05:12:07 ERROR the disk is full";
cbor::date_time time;
cbor::from_chars(line, time);

cbor::local_period night;
cbor::from_chars("2026-12-31T05:00/2026-12-31T06:00", night);
night.contains(time.local)
