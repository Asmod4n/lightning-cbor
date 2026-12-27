std::vector<std::byte> message;
cbor::structs::encode(message, sensor{7, "boiler", {"cellar"}});
cbor::structs::encode(message, sensor{8, "pump", {}});

const auto first = cbor::doc_end(message);
first.offset
