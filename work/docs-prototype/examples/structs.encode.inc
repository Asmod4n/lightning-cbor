const sensor boiler{7, "boiler", {"cellar", "house 3"}};
std::vector<std::byte> message;
cbor::structs::encode(message, boiler);
message.size()
