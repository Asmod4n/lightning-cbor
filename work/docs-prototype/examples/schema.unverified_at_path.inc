const sensor boiler{7, "boiler", {"cellar", "house 3"}};
std::vector<std::byte> message;
cbor::schema::encode(message, boiler);

std::string second;
cbor::schema::unverified_at_path<"$.places[1]", sensor>(message, second);
second
