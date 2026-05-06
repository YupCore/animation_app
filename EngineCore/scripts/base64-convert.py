import base64
import argparse
import sys
import os

def decode_base64_file(input_path, output_path):
    """
    Reads a base64 encoded text file and writes the decoded bytes to a binary file.
    """
    # Check if input file exists
    if not os.path.exists(input_path):
        print(f"Error: The input file '{input_path}' was not found.")
        sys.exit(1)

    try:
        # Open the input text file
        with open(input_path, 'r', encoding='utf-8') as text_file:
            encoded_data = text_file.read()

        # Perform the decoding
        decoded_data = base64.b64decode(encoded_data)

        # Write to the output binary file
        with open(output_path, 'wb') as bin_file:
            bin_file.write(decoded_data)

        print(f"Success! Decoded content written to '{output_path}'.")

    except base64.binascii.Error:
        print("Error: The input file does not contain valid Base64 data.")
    except Exception as e:
        print(f"An unexpected error occurred: {e}")

def main():
    # Initialize argument parser
    parser = argparse.ArgumentParser(description="Decode a Base64 text file into a binary file.")
    
    # Add arguments (param1 and param2)
    parser.add_argument("input_file", help="Path to the Base64 encoded text file (.txt)")
    parser.add_argument("output_file", help="Path to the output binary file (.bin)")

    args = parser.parse_args()

    # Run the decoder
    decode_base64_file(args.input_file, args.output_file)

if __name__ == "__main__":
    main()